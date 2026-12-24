// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <base/util/compiler_workarounds.h>
#include <simdjson/implementation.h>

#include <simdjson/dom.h>

export module nom.feed_handler:crypto_com_feed_parser;

import std;
import nom.core;
import nom.market;
import nom.md;
import :crypto_com_feed_events;

export namespace nom::crypto_com
{
    template <typename Traits> class feed_parser
    {
        using relay = nom::relay<Traits>;
        using object = simdjson::dom::object;
        using array = simdjson::dom::array;

    public:
        class context_mixin
        {
        public:
            const crypto_com::feed_data& feed_data() const noexcept
            {
                return feed_data_;
            }

        private:
            friend feed_parser;
            crypto_com::feed_data feed_data_{};
        };

        feed_parser() : last_sequence_(instrument_count())
        {
        }

        void on_response(const nom::event::market_data& record)
        {
            const auto message = parser_.parse_unpadded(record.payload).value();
            // Initial subscription replies can carry ticker and trade rows. Only skip replies without a result.
            auto result = message["result"];
            if (result.error() == simdjson::NO_SUCH_FIELD || result.value().is_null())
                return;

            const auto channel = result.value()["channel"].get_string().value();
            const bool is_book = channel == "book" || channel == "book.update";
            if (!is_book && channel != "ticker" && channel != "trade")
                return;
            auto& data = nom::ctx(this).feed_data_;
            const auto rows = result.value()["data"].get_array().value();
            for (const auto entry : rows)
            {
                const auto row = entry.get_object().value();
                const auto ms = row["t"].get_int64().value();
                if (ms < 0 || ms > clock::unix_milliseconds(clock::time_point::max()))
                    throw std::invalid_argument("Invalid Crypto.com timestamp");
                data.orig_ts = clock::time_point{std::chrono::milliseconds{ms}};
                if (is_book)
                    parse_book(channel, row, data);
                else if (channel == "ticker")
                    parse_ticker(row, data);
                else
                    parse_trade(row, data);
            }
        }

    private:
        // GCC 16 loses the bridge's initialization order when it inlines this lookup into the constructor.
        NOM_GCC16_NOINLINE std::size_t instrument_count() const noexcept
        {
            return nom::ctx(this).instruments().size();
        }

        void parse_book(std::string_view channel, object row, feed_data& data)
        {
            const auto instr = nom::ctx(this).feed_instrument();
            auto& previous = last_sequence_[instr->id.id];
            const auto sequence = row["u"].get_uint64().value();
            if (channel == "book")
                relay::pass_response(this, event::start_snapshot{});
            else
            {
                const auto predecessor = row["pu"].get_uint64().value();
                if (previous != predecessor)
                    throw std::runtime_error(
                        std::format("Crypto.com {} book gap before change {}, expected predecessor {}",
                                    instr->symbol.name,
                                    sequence,
                                    predecessor));
                row = row["update"].get_object().value();
                relay::pass_response(this, event::start_depth_update{});
            }

            auto& level = *std::construct_at(&data.level);
            parse_levels<side::buy>(row["bids"].get_array().value(), level);
            parse_levels<side::sell>(row["asks"].get_array().value(), level);
            previous = sequence;
            relay::pass_response(this, event::finish_depth_update{});
        }

        template <side Side> void parse_levels(array levels, feed_data::quote& level)
        {
            for (const auto entry : levels)
            {
                const auto fields = entry.get_array().value();
                if (fields.size() < 2)
                    throw std::invalid_argument("Expected Crypto.com book price and quantity");
                auto field = fields.begin();
                level.price = (*field).get_string().value();
                level.qty = (*++field).get_string().value();
                relay::pass_response(this, event::level<Side>{});
            }
        }

        void parse_ticker(object row, feed_data& data)
        {
            auto& ticker = *std::construct_at(&data.ticker);
            ticker.bid.price = row["b"].get_string().value();
            ticker.bid.qty = row["bs"].get_string().value();
            ticker.ask.price = row["k"].get_string().value();
            ticker.ask.qty = row["ks"].get_string().value();
            relay::pass_response(this, event::ticker{});
        }

        void parse_trade(object row, feed_data& data)
        {
            auto& trade = *std::construct_at(&data.trade);
            trade.price = row["p"].get_string().value();
            trade.qty = row["q"].get_string().value();
            trade.trade_id = row["d"].get_string().value();
            const auto direction = row["s"].get_string().value();
            if (direction == "BUY")
                trade.side = side::buy;
            else if (direction == "SELL")
                trade.side = side::sell;
            else
                throw std::invalid_argument("Unknown Crypto.com trade side");
            relay::pass_response(this, event::trade{});
        }

        simdjson::dom::parser parser_;
        std::vector<std::optional<std::uint64_t>> last_sequence_;
    };
} // namespace nom::crypto_com
