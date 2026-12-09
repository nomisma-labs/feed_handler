// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <simdjson/implementation.h>
#include <spd_logger/logging.h>

// The DOM headers use the parser implementation declared above.
#include <simdjson/dom.h>

// Read directly into the destination. A failed read skips the current message, row, or level.
#define NOM_OKX_READ(RESULT, DESTINATION, FIELD)                                                                       \
    do                                                                                                                 \
    {                                                                                                                  \
        if (const auto nom_okx_error = (RESULT).get(DESTINATION); nom_okx_error)                                       \
        {                                                                                                              \
            LERROR("OKX {} invalid {} ({})", this->current_symbol(), FIELD, simdjson::error_message(nom_okx_error));   \
            return;                                                                                                    \
        }                                                                                                              \
    } while (false)

export module nom.feed_handler:okx_feed_parser;

import std;
import nom.core;
import nom.market;
import nom.md;
import :okx_feed_events;

export namespace nom::okx
{
    /**
     * Decodes public OKX `books`, `tickers`, and `trades` messages for `okx::ob_builder`.
     * Expects one JSON object per `nom::event::market_data`. The feeder supplies the receive time and selects
     * the instrument in the assembly context. The symbol is determined by the data source, the `instId` field is
     * disregarded (which means that symbol validation is not part of feed parser)
     *
     * Each book row starts with `event::start_snapshot` or `event::start_depth_update`. The parser emits
     * `event::level<Side>` for each bid followed by each ask, then `event::finish_depth_update`.
     * It logs and skips levels with a missing or non-string price or quantity.
     * Each ticker or trade row produces one event. These notifications are empty. During a callback the builder
     * reads `okx_feed_data()` from the assembly context. The receive time belongs to the message and
     * the exchange time to the row. The parser reuses the level, ticker, or trade fields as it advances.
     * Prices and quantities stay as text. A consumer that retains text beyond its callback must copy it.
     *
     * `parse_unpadded()` reads the payload directly. The DOM stores decoded strings in its own buffer.
     * `simdjson::ondemand::parser::visit()` could borrow strings without JSON escapes directly from the payload
     * if the feeder guaranteed `simdjson::SIMDJSON_PADDING` readable bytes after it. A visitor would still
     * need the row's `ts` for the opening book event, even when `ts` follows the levels on the wire.
     */
    template <typename Traits> class feed_parser
    {
        using json_element = simdjson::dom::element;
        using array = simdjson::dom::array;
        using relay = ::nom::relay<Traits>;

    public:
        class context_mixin
        {
        public:
            const feed_data& okx_feed_data() const noexcept
            {
                return feed_data_;
            }

        private:
            friend feed_parser;
            feed_data feed_data_{};
        };

        /**
         * A complete books update in `record.payload`. The action applies to every row in `data`.
         * @code{.json}
         * {"arg":{"channel":"books","instId":"BTC-USDT"},"action":"update",
         *  "data":[{"asks":[],"bids":[["46806.9","0.49127664","0","4"]],"ts":"1796693819507",
         *           "checksum":0,"seqId":86550473569,"prevSeqId":86550473552}]}
         * @endcode
         */
        void on_response(const nom::event::market_data& record)
        {
            if (record.payload.empty())
            {
                LERROR("OKX {} received empty JSON", current_symbol());
                return;
            }

            json_element message;
            const auto error = parser_.parse_unpadded(record.payload).get(message);
            if (error)
            {
                if (error == simdjson::MEMALLOC)
                    LFATAL("OKX {} parser failed to allocate memory for {} bytes",
                           current_symbol(),
                           record.payload.size());
                LERROR("OKX {} invalid JSON ({})", current_symbol(), simdjson::error_message(error));
                return;
            }
            if (!message.is_object())
            {
                LERROR("OKX {} expected a JSON object", current_symbol());
                return;
            }
            if (message["event"].error() == simdjson::SUCCESS)
                return;

            std::string_view channel;
            NOM_OKX_READ(message["arg"]["channel"].get_string(), channel, "arg.channel");
            if (channel != "books" && channel != "tickers" && channel != "trades")
                return;

            array rows;
            NOM_OKX_READ(message["data"].get_array(), rows, "data");
            auto& data = nom::ctx(this).feed_data_;
            data.received_at = record.received_at;
            const auto parse_channel_rows = [&](const auto& parse_row)
            {
                for (const json_element row : rows)
                    parse_timestamped_row(row, data, parse_row);
            };

            if (channel == "books")
            {
                std::string_view action;
                NOM_OKX_READ(message["action"].get_string(), action, "action");
                auto& level = *std::construct_at(&data.level);
                if (action == "snapshot")
                    parse_channel_rows([&](const json_element& row)
                                       { parse_book_row<event::start_snapshot>(row, level); });
                else if (action == "update")
                    parse_channel_rows([&](const json_element& row)
                                       { parse_book_row<event::start_depth_update>(row, level); });
                else
                    LERROR("OKX {} unknown books action '{}'", current_symbol(), action);
            }
            else if (channel == "tickers")
            {
                auto& ticker = *std::construct_at(&data.ticker);
                parse_channel_rows([&](const json_element& row) { parse_ticker_row(row, ticker); });
            }
            else
            {
                auto& trade = *std::construct_at(&data.trade);
                parse_channel_rows([&](const json_element& row) { parse_trade_row(row, trade); });
            }
        }

    private:
        const ::nom::symbol& current_symbol() const noexcept
        {
            return nom::ctx(this).current_instrument()->symbol;
        }

        /**
         * One json_element of `data`, here from the trades channel. Every row supplies `ts` in Unix milliseconds.
         * @code{.json}
         * {"instId":"BTC-USDT","tradeId":"1103093883","px":"46815.8","sz":"0.00001501",
         *  "side":"buy","ts":"1796693806691","count":"1","source":"0","seqId":86550447274}
         * @endcode
         */
        template <typename ParseRow>
        void parse_timestamped_row(const json_element& row, feed_data& data, const ParseRow& parse_row)
        {
            std::string_view ts;
            NOM_OKX_READ(row["ts"].get_string(), ts, "ts");
            constexpr auto max_ms = clock::unix_milliseconds(clock::time_point::max());
            std::chrono::milliseconds::rep ms{};
            const auto end = ts.data() + ts.size();
            const auto [ptr, ec] = std::from_chars(ts.data(), end, ms);
            if (ec != std::errc{} || ptr != end || ms < 0 || ms > max_ms)
            {
                LERROR("OKX {} invalid timestamp '{}'", current_symbol(), ts);
                return;
            }
            data.exchange_time = clock::time_point{std::chrono::milliseconds{ms}};
            parse_row(row);
        }

        /**
         * A books snapshot row, shortened to one level per side. Updates use the same arrays.
         * @code{.json}
         * {"asks":[["46814.7","0.2352883","0","4"]],"bids":[["46814.6","0.24599941","0","3"]],
         *  "ts":"1796693806207","checksum":0,"seqId":86550446838,"prevSeqId":-1}
         * @endcode
         * @tparam BookRowStartEvent `event::start_snapshot` for a snapshot or `event::start_depth_update` for an
         * update.
         */
        template <typename BookRowStartEvent> void parse_book_row(const json_element& row, feed_data::quote& level)
        {
            array bids, asks;
            NOM_OKX_READ(row["bids"].get_array(), bids, "bids");
            NOM_OKX_READ(row["asks"].get_array(), asks, "asks");

            relay::pass_response(this, BookRowStartEvent{});
            for (const json_element entry : bids)
                parse_book_level<side::buy>(entry, level);
            for (const json_element entry : asks)
                parse_book_level<side::sell>(entry, level);
            relay::pass_response(this, event::finish_depth_update{});
        }

        /**
         * One entry from `bids` or `asks`. The first two strings are the price and quantity.
         * @code{.json}
         * ["46814.6","0.24599941","0","3"]
         * @endcode
         */
        template <nom::side Side> void parse_book_level(const json_element& entry, feed_data::quote& level)
        {
            array fields;
            NOM_OKX_READ(entry.get_array(), fields, "level");
            if (fields.size() < 2)
            {
                LERROR(
                    "OKX {} expected price and quantity in book level, got {} fields", current_symbol(), fields.size());
                return;
            }

            auto field = fields.begin();
            NOM_OKX_READ((*field).get_string(), level.price, "level price");
            ++field;
            NOM_OKX_READ((*field).get_string(), level.qty, "level quantity");
            relay::pass_response(this, event::level<Side>{});
        }

        /**
         * The ticker supplies the best bid and ask. OKX also includes the last trade price (`last`) and size
         * (`lastSz`). We skip those fields for now. They could help synchronize the ticker, trade, and depth
         * streams in the future.
         * @code{.json}
         * {"instType":"SPOT","instId":"BTC-USDT","bidPx":"46814.6","bidSz":"0.06",
         *  "askPx":"46814.7","askSz":"0.2352883","last":"46814.7","lastSz":"0.000041","ts":"1796693805874"}
         * @endcode
         */
        void parse_ticker_row(const json_element& row, feed_data::ticker_quotes& ticker)
        {
            NOM_OKX_READ(row["bidPx"].get_string(), ticker.bid.price, "bidPx");
            NOM_OKX_READ(row["bidSz"].get_string(), ticker.bid.qty, "bidSz");
            NOM_OKX_READ(row["askPx"].get_string(), ticker.ask.price, "askPx");
            NOM_OKX_READ(row["askSz"].get_string(), ticker.ask.qty, "askSz");
            relay::pass_response(this, event::ticker{});
        }

        /**
         * A trade row with its exchange ID, price, size, and taker side.
         * @code{.json}
         * {"instId":"BTC-USDT","tradeId":"1103093886","px":"46816.3","sz":"0.05663305",
         *  "side":"sell","ts":"1796693806694","count":"2","source":"0","seqId":86550447430}
         * @endcode
         */
        void parse_trade_row(const json_element& row, feed_data::trade_fields& trade)
        {
            NOM_OKX_READ(row["px"].get_string(), trade.price, "px");
            NOM_OKX_READ(row["sz"].get_string(), trade.qty, "sz");
            NOM_OKX_READ(row["tradeId"].get_string(), trade.trade_id, "tradeId");
            std::string_view side;
            NOM_OKX_READ(row["side"].get_string(), side, "side");
            if (side == "buy")
                trade.side = nom::side::buy;
            else if (side == "sell")
                trade.side = nom::side::sell;
            else
            {
                LERROR("OKX {} invalid trade side '{}'", current_symbol(), side);
                return;
            }
            relay::pass_response(this, event::trade{});
        }

        simdjson::dom::parser parser_;
    };
} // namespace nom::okx

#undef NOM_OKX_READ
