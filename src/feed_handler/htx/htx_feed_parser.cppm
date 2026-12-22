// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <simdjson/implementation.h>

#include <simdjson/dom.h>

export module nom.feed_handler:htx_feed_parser;

import std;
import nom.core;
import nom.market;
import nom.md;
import :native_feed;

export namespace nom::htx
{
    using feed_data = nom::detail::native_feed_data<double>;
    namespace event = nom::detail::native_event;
    template <typename Traits> using ob_builder = nom::detail::native_ob_builder<Traits>;

    template <typename Traits> class feed_parser
    {
        using relay = nom::relay<Traits>;
        using object = simdjson::dom::object;
        using array = simdjson::dom::array;

    public:
        class context_mixin
        {
        public:
            const htx::feed_data& feed_data() const noexcept
            {
                return feed_data_;
            }

        private:
            friend feed_parser;
            htx::feed_data feed_data_{};
        };

        feed_parser()
        {
            // Spot trades include a composite id wider than uint64 in addition to tradeId.
            parser_.number_as_string(true);
        }

        void on_response(const nom::event::market_data& record)
        {
            const auto message = parser_.parse_unpadded(record.payload).value();
            auto channel = message["ch"].get_string();
            if (channel.error() == simdjson::NO_SUCH_FIELD)
                return; // Subscription replies and pings also appear in captures.

            auto& ctx = nom::ctx(this);
            auto& data = ctx.feed_data_;
            data.recv_ts = record.recv_ts;
            const auto tick = message["tick"].get_object().value();
            const bool spot = ctx.feed_instrument()->symbol.exchange == exchange::htx_spot;
            if (channel.value().ends_with(".depth.step0"))
                parse_book(tick, data);
            else if (channel.value().ends_with(".bbo"))
                parse_ticker(tick, data, spot);
            else if (channel.value().ends_with(".trade.detail"))
            {
                const auto trades = tick["data"].get_array().value();
                for (const auto row : trades)
                    parse_trade(row.get_object().value(), data, spot);
            }
        }

    private:
        static clock::time_point timestamp(const object& row, std::string_view key = "ts")
        {
            const auto ms = row[key].get_int64().value();
            if (ms < 0 || ms > clock::unix_milliseconds(clock::time_point::max()))
                throw std::invalid_argument("Invalid HTX timestamp");
            return clock::time_point{std::chrono::milliseconds{ms}};
        }

        static feed_data::quote parse_quote(array fields)
        {
            if (fields.size() != 2)
                throw std::invalid_argument("Expected HTX [price, amount]");
            auto field = fields.begin();
            return {(*field).get_double().value(), (*++field).get_double().value()};
        }

        void parse_book(object tick, feed_data& data)
        {
            data.orig_ts = timestamp(tick);
            relay::pass_response(this, event::start_snapshot{});
            auto& level = *std::construct_at(&data.level);
            parse_levels<side::buy>(tick["bids"].get_array().value(), level);
            parse_levels<side::sell>(tick["asks"].get_array().value(), level);
            relay::pass_response(this, event::finish_depth_update{});
        }

        template <side Side> void parse_levels(array levels, feed_data::quote& level)
        {
            for (const auto entry : levels)
            {
                level = parse_quote(entry.get_array().value());
                relay::pass_response(this, event::level<Side>{});
            }
        }

        void parse_ticker(object tick, feed_data& data, bool spot)
        {
            data.orig_ts = timestamp(tick, spot ? "quoteTime" : "ts");
            auto& ticker = *std::construct_at(&data.ticker);
            if (spot)
            {
                ticker.bid = {tick["bid"].get_double().value(), tick["bidSize"].get_double().value()};
                ticker.ask = {tick["ask"].get_double().value(), tick["askSize"].get_double().value()};
            }
            else
            {
                ticker.bid = parse_quote(tick["bid"].get_array().value());
                ticker.ask = parse_quote(tick["ask"].get_array().value());
            }
            relay::pass_response(this, event::ticker{});
        }

        void parse_trade(object row, feed_data& data, bool spot)
        {
            data.orig_ts = timestamp(row);
            auto& trade = *std::construct_at(&data.trade);
            trade.price = row["price"].get_double().value();
            // Perpetual depth and trades both use contract counts. "quantity" is in base units.
            trade.qty = row["amount"].get_double().value();
            const auto direction = row["direction"].get_string().value();
            if (direction == "buy")
                trade.side = side::buy;
            else if (direction == "sell")
                trade.side = side::sell;
            else
                throw std::invalid_argument("Unknown HTX trade direction");
            const auto id = row[spot ? "tradeId" : "id"].get_uint64().value();
            const auto end = std::to_chars(std::begin(trade_id_), std::end(trade_id_), id).ptr;
            trade.trade_id = std::string_view{trade_id_, end};
            relay::pass_response(this, event::trade{});
        }

        simdjson::dom::parser parser_;
        char trade_id_[std::numeric_limits<std::uint64_t>::digits10 + 1];
    };
} // namespace nom::htx
