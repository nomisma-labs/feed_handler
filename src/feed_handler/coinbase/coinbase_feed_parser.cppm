// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <simdjson/implementation.h>

#include <simdjson/dom.h>

export module nom.feed_handler:coinbase_feed_parser;

import std;
import nom.core;
import nom.market;
import nom.md;
import :deribit_feed_parser;
import :native_feed;

export namespace nom::coinbase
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
            const coinbase::feed_data& feed_data() const noexcept
            {
                return feed_data_;
            }

        private:
            friend feed_parser;
            coinbase::feed_data feed_data_{};
        };

        void on_response(const nom::event::market_data& record)
        {
            const auto message = parser_.parse_unpadded(record.payload).get_object().value();
            auto& ctx = nom::ctx(this);
            auto& data = ctx.feed_data_;
            data.recv_ts = record.recv_ts;
            if (ctx.feed_instrument()->symbol.exchange == exchange::coinbase_perp)
                return perp_.parse(this, message, data);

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
            std::ispanstream input{text};
            input.imbue(std::locale::classic());
            clock::time_point time;
            if (!std::chrono::from_stream(input, "%FT%TZ", time) || input.peek() != std::char_traits<char>::eof())
                throw std::invalid_argument("Invalid Coinbase timestamp");
            return time;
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
            data.orig_ts = snapshot && time.error() == simdjson::NO_SUCH_FIELD ? data.recv_ts : timestamp(time.value());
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

        simdjson::dom::parser parser_;
        deribit::detail::subscription_parser<Traits> perp_{this};
        char trade_id_[std::numeric_limits<std::uint64_t>::digits10 + 1];
    };
} // namespace nom::coinbase
