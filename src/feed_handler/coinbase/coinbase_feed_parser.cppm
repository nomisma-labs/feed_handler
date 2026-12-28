// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <base/util/compiler_workarounds.h>
#include <simdjson/implementation.h>

#include <simdjson/dom.h>

export module nom.feed_handler:coinbase_feed_parser;

import std;
import nom.core;
import nom.market;
import nom.md;
import :coinbase_feed_events;

export namespace nom::coinbase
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
            const coinbase::feed_data& feed_data() const noexcept
            {
                return feed_data_;
            }

        private:
            friend feed_parser;
            coinbase::feed_data feed_data_{};
        };

        feed_parser() : last_change_(instrument_count())
        {
        }

        void on_response(const nom::event::market_data& record)
        {
            const auto message = parser_.parse_unpadded(record.payload).get_object().value();
            auto& ctx = nom::ctx(this);
            auto& data = ctx.feed_data_;
            if (ctx.feed_instrument()->symbol.exchange == exchange::coinbase_perp)
                return parse_perp(message, data);

            const auto type = message["type"].get_string().value();
            if (type == "snapshot" || type == "l2update")
                parse_book(message, data, type == "snapshot");
            else if (type == "ticker")
                parse_ticker(message, data);
            else if (type == "match" || type == "last_match")
                parse_trade(message, data);
        }

    private:
        static clock::time_point timestamp(std::string_view text)
        {
            // Normalize ISO 8601 UTC seconds with up to six fractional digits for clock::parse_utc.
            char utc[] = "0000-00-00 00:00:00.000000Z";
            if (text.size() < 20 || text.size() > sizeof(utc) - 1 || text[10] != 'T' || text.back() != 'Z')
                throw std::invalid_argument("Invalid Coinbase timestamp");
            std::copy_n(text.data(), 19, utc);
            utc[10] = ' ';
            if (text.size() > 20)
            {
                if (text[19] != '.' || text.size() == 21)
                    throw std::invalid_argument("Invalid Coinbase timestamp");
                std::copy_n(text.data() + 20, text.size() - 21, utc + 20);
            }
            if (const auto time = clock::parse_utc(utc))
                return *time;
            throw std::invalid_argument("Invalid Coinbase timestamp");
        }

        static double number(std::string_view text)
        {
            double value{};
            const auto end = text.data() + text.size();
            const auto [ptr, ec] = std::from_chars(text.data(), end, value);
            if (ec != std::errc{} || ptr != end || !std::isfinite(value))
                throw std::invalid_argument("Invalid Coinbase price or size");
            return value;
        }

        void parse_book(object row, feed_data& data, bool snapshot)
        {
            auto time = row["time"].get_string();
            data.orig_ts = snapshot && time.error() == simdjson::NO_SUCH_FIELD ? nom::ctx(this).feed_recv_ts()
                                                                               : timestamp(time.value());
            auto& level = *std::construct_at(&data.level);
            if (snapshot)
            {
                relay::pass_response(this, event::start_snapshot{});
                parse_levels<side::buy>(row["bids"].get_array().value(), level);
                parse_levels<side::sell>(row["asks"].get_array().value(), level);
            }
            else
            {
                relay::pass_response(this, event::start_depth_update{});
                const auto changes = row["changes"].get_array().value();
                for (const auto entry : changes)
                {
                    const auto fields = entry.get_array().value();
                    if (fields.size() != 3)
                        throw std::invalid_argument("Expected Coinbase [side, price, size]");
                    auto field = fields.begin();
                    const auto direction = (*field).get_string().value();
                    level.price = number((*++field).get_string().value());
                    level.qty = number((*++field).get_string().value());
                    if (direction == "buy")
                        relay::pass_response(this, event::level<side::buy>{});
                    else if (direction == "sell")
                        relay::pass_response(this, event::level<side::sell>{});
                    else
                        throw std::invalid_argument("Unknown Coinbase book side");
                }
            }
            relay::pass_response(this, event::finish_depth_update{});
        }

        template <side Side> void parse_levels(array levels, feed_data::quote& level)
        {
            for (const auto entry : levels)
            {
                const auto fields = entry.get_array().value();
                if (fields.size() != 2)
                    throw std::invalid_argument("Expected Coinbase [price, size]");
                auto field = fields.begin();
                level.price = number((*field).get_string().value());
                level.qty = number((*++field).get_string().value());
                relay::pass_response(this, event::level<Side>{});
            }
        }

        void parse_ticker(object row, feed_data& data)
        {
            data.orig_ts = timestamp(row["time"].get_string().value());
            auto& ticker = *std::construct_at(&data.ticker);
            ticker.bid.price = number(row["best_bid"].get_string().value());
            ticker.bid.qty = number(row["best_bid_size"].get_string().value());
            ticker.ask.price = number(row["best_ask"].get_string().value());
            ticker.ask.qty = number(row["best_ask_size"].get_string().value());
            relay::pass_response(this, event::ticker{});
        }

        void parse_trade(object row, feed_data& data)
        {
            data.orig_ts = timestamp(row["time"].get_string().value());
            auto& trade = *std::construct_at(&data.trade);
            trade.price = number(row["price"].get_string().value());
            trade.qty = number(row["size"].get_string().value());
            // Coinbase spot reports the maker's side. The trade event describes the aggressor.
            const auto maker = row["side"].get_string().value();
            if (maker == "buy")
                trade.side = side::sell;
            else if (maker == "sell")
                trade.side = side::buy;
            else
                throw std::invalid_argument("Unknown Coinbase trade side");
            const auto id = row["trade_id"].get_uint64().value();
            const auto result = std::to_chars(std::begin(trade_id_), std::end(trade_id_), id);
            trade.trade_id = std::string_view{trade_id_, result.ptr};
            relay::pass_response(this, event::trade{});
        }

        // Coinbase perpetuals use JSON-RPC subscriptions and per-instrument book change IDs.
        void parse_perp(const object& message, feed_data& data)
        {
            auto method = message["method"].get_string();
            if (method.error() == simdjson::NO_SUCH_FIELD || method.value() != "subscription")
                return;

            const auto params = message["params"].get_object().value();
            const auto channel = params["channel"].get_string().value();
            if (channel.starts_with("book."))
                parse_perp_book(params["data"].get_object().value(), data);
            else if (channel.starts_with("ticker."))
                parse_perp_ticker(params["data"].get_object().value(), data);
            else if (channel.starts_with("trades."))
            {
                const auto trades = params["data"].get_array().value();
                for (const auto row : trades)
                    parse_perp_trade(row.get_object().value(), data);
            }
        }

        // GCC 16 loses the bridge's initialization order when it inlines this lookup into the constructor.
        NOM_GCC16_NOINLINE std::size_t instrument_count() const noexcept
        {
            return nom::ctx(this).instruments().size();
        }

        static clock::time_point perp_timestamp(const object& row)
        {
            const auto ms = row["timestamp"].get_int64().value();
            if (ms < 0 || ms > clock::unix_milliseconds(clock::time_point::max()))
                throw std::invalid_argument("Invalid Coinbase perpetual timestamp");
            return clock::time_point{std::chrono::milliseconds{ms}};
        }

        void parse_perp_book(object row, feed_data& data)
        {
            data.orig_ts = perp_timestamp(row);
            const auto type = row["type"].get_string().value();
            const auto change_id = row["change_id"].get_uint64().value();
            auto& previous = last_change_[nom::ctx(this).feed_instrument()->id.id];
            if (type == "snapshot")
                relay::pass_response(this, event::start_snapshot{});
            else if (type == "change")
            {
                const auto expected = row["prev_change_id"].get_uint64().value();
                if (previous != expected)
                    throw std::runtime_error(
                        std::format("Coinbase perpetual {} book gap before change {}, expected predecessor {}",
                                    nom::ctx(this).feed_instrument()->symbol.name,
                                    change_id,
                                    expected));
                relay::pass_response(this, event::start_depth_update{});
            }
            else
                throw std::invalid_argument("Unknown Coinbase perpetual book update type");

            auto& level = *std::construct_at(&data.level);
            parse_perp_levels<side::buy>(row["bids"].get_array().value(), level);
            parse_perp_levels<side::sell>(row["asks"].get_array().value(), level);
            previous = change_id;
            relay::pass_response(this, event::finish_depth_update{});
        }

        template <side Side> void parse_perp_levels(array levels, feed_data::quote& level)
        {
            // Each row is [action, price, amount]. New and change both carry absolute amounts.
            for (const auto entry : levels)
            {
                const auto fields = entry.get_array().value();
                if (fields.size() != 3)
                    throw std::invalid_argument("Expected Coinbase perpetual [action, price, amount]");
                auto field = fields.begin();
                const auto action = (*field).get_string().value();
                if (action != "new" && action != "change" && action != "delete")
                    throw std::invalid_argument("Unknown Coinbase perpetual book action");
                level.price = (*++field).get_double().value();
                level.qty = action == "delete" ? 0 : (*++field).get_double().value();
                relay::pass_response(this, event::level<Side>{});
            }
        }

        void parse_perp_ticker(object row, feed_data& data)
        {
            data.orig_ts = perp_timestamp(row);
            auto& ticker = *std::construct_at(&data.ticker);
            ticker.ask.price = row["best_ask_price"].get_double().value();
            ticker.bid.price = row["best_bid_price"].get_double().value();
            ticker.ask.qty = row["best_ask_amount"].get_double().value();
            ticker.bid.qty = row["best_bid_amount"].get_double().value();
            relay::pass_response(this, event::ticker{});
        }

        void parse_perp_trade(object row, feed_data& data)
        {
            data.orig_ts = perp_timestamp(row);
            auto& trade = *std::construct_at(&data.trade);
            trade.price = row["price"].get_double().value();
            const auto direction = row["direction"].get_string().value();
            if (direction == "buy")
                trade.side = side::buy;
            else if (direction == "sell")
                trade.side = side::sell;
            else
                throw std::invalid_argument("Unknown Coinbase perpetual trade direction");
            trade.qty = row["amount"].get_double().value();
            trade.trade_id = row["trade_id"].get_string().value();
            relay::pass_response(this, event::trade{});
        }

        simdjson::dom::parser parser_;
        std::vector<std::optional<std::uint64_t>> last_change_;
        char trade_id_[std::numeric_limits<std::uint64_t>::digits10 + 1];
    };
} // namespace nom::coinbase
