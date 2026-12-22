// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <simdjson/implementation.h>

#include <simdjson/dom.h>

export module nom.feed_handler:crypto_com_feed_parser;

import std;
import nom.core;
import nom.market;
import nom.md;
import :native_feed;

export namespace nom::crypto_com
{
    using feed_data = nom::detail::native_feed_data<std::string_view>;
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
            const crypto_com::feed_data& feed_data() const noexcept
            {
                return feed_data_;
            }

        private:
            friend feed_parser;
            crypto_com::feed_data feed_data_{};
        };

        void on_response(const nom::event::market_data& record)
        {
            const auto message = parser_.parse_unpadded(record.payload).value();
            // Initial subscription replies can carry ticker and trade rows. Only skip replies without a result.
            auto result = message["result"].get_object();
            if (result.error() == simdjson::NO_SUCH_FIELD)
                return;

            const auto channel = result.value()["channel"].get_string().value();
            if (channel != "book" && channel != "ticker" && channel != "trade")
                return;
            auto& data = nom::ctx(this).feed_data_;
            data.recv_ts = record.recv_ts;
            const auto rows = result.value()["data"].get_array().value();
            for (const auto entry : rows)
            {
                const auto row = entry.get_object().value();
                const auto ms = row["t"].get_int64().value();
                if (ms < 0 || ms > clock::unix_milliseconds(clock::time_point::max()))
                    throw std::invalid_argument("Invalid Crypto.com timestamp");
                data.orig_ts = clock::time_point{std::chrono::milliseconds{ms}};
                if (channel == "book")
                    parse_book(row, data);
                else if (channel == "ticker")
                    parse_ticker(row, data);
                else
                    parse_trade(row, data);
            }
        }

    private:
        void parse_book(object row, feed_data& data)
        {
            // book.<instrument>.10 always replaces both sides of the book.
            auto& level = *std::construct_at(&data.level);
            relay::pass_response(this, event::start_snapshot{});
            parse_levels<side::buy>(row["bids"].get_array().value(), level);
            parse_levels<side::sell>(row["asks"].get_array().value(), level);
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
    };
} // namespace nom::crypto_com
