// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <base/util/compiler_workarounds.h>
#include <simdjson/implementation.h>

#include <simdjson/dom.h>

export module nom.feed_handler:deribit_feed_parser;

import std;
import nom.core;
import nom.market;
import nom.md;
import :deribit_feed_events;

namespace nom::deribit::detail
{
    // The Deribit and Coinbase perpetual feeds use the same public JSON-RPC protocol.
    template <typename Traits> class subscription_parser
    {
        using relay = nom::relay<Traits>;
        using object = simdjson::dom::object;
        using array = simdjson::dom::array;

    public:
        // GCC 16 loses the bridge's initialization order when it inlines this lookup into the constructor.
        NOM_GCC16_NOINLINE explicit subscription_parser(auto* node) : last_change_(nom::ctx(node).instruments().size())
        {
        }

        void parse(auto* node, const object& message, feed_data& data)
        {
            auto method = message["method"].get_string();
            if (method.error() == simdjson::NO_SUCH_FIELD || method.value() != "subscription")
                return;

            const auto params = message["params"].get_object().value();
            const auto channel = params["channel"].get_string().value();
            if (channel.starts_with("book."))
                parse_book(node, params["data"].get_object().value(), data);
            else if (channel.starts_with("ticker."))
                parse_ticker(node, params["data"].get_object().value(), data);
            else if (channel.starts_with("trades."))
            {
                const auto trades = params["data"].get_array().value();
                for (const auto row : trades)
                    parse_trade(node, row.get_object().value(), data);
            }
        }

    private:
        static clock::time_point timestamp(const object& row)
        {
            const auto ms = row["timestamp"].get_int64().value();
            if (ms < 0 || ms > clock::unix_milliseconds(clock::time_point::max()))
                throw std::invalid_argument("Invalid Deribit timestamp");
            return clock::time_point{std::chrono::milliseconds{ms}};
        }

        void parse_book(auto* node, object row, feed_data& data)
        {
            data.orig_ts = timestamp(row);
            const auto type = row["type"].get_string().value();
            const auto change_id = row["change_id"].get_uint64().value();
            auto& previous = last_change_[nom::ctx(node).feed_instrument()->id.id];
            if (type == "snapshot")
                relay::pass_response(node, event::start_snapshot{});
            else if (type == "change")
            {
                const auto expected = row["prev_change_id"].get_uint64().value();
                if (previous != expected)
                    throw std::runtime_error(
                        std::format("Deribit {} book gap before change {}, expected predecessor {}",
                                    nom::ctx(node).feed_instrument()->symbol.name,
                                    change_id,
                                    expected));
                relay::pass_response(node, event::start_depth_update{});
            }
            else
                throw std::invalid_argument("Unknown Deribit book update type");

            auto& level = *std::construct_at(&data.level);
            parse_levels<side::buy>(node, row["bids"].get_array().value(), level);
            parse_levels<side::sell>(node, row["asks"].get_array().value(), level);
            previous = change_id;
            relay::pass_response(node, event::finish_depth_update{});
        }

        template <side Side> void parse_levels(auto* node, array levels, feed_data::quote& level)
        {
            // Each row is [action, price, amount]. New and change both carry absolute amounts.
            for (const auto entry : levels)
            {
                const auto fields = entry.get_array().value();
                if (fields.size() != 3)
                    throw std::invalid_argument("Expected Deribit [action, price, amount]");
                auto field = fields.begin();
                const auto action = (*field).get_string().value();
                if (action != "new" && action != "change" && action != "delete")
                    throw std::invalid_argument("Unknown Deribit book action");
                level.price = (*++field).get_double().value();
                level.qty = action == "delete" ? 0 : (*++field).get_double().value();
                relay::pass_response(node, event::level<Side>{});
            }
        }

        void parse_ticker(auto* node, object row, feed_data& data)
        {
            data.orig_ts = timestamp(row);
            auto& ticker = *std::construct_at(&data.ticker);
            ticker.ask.price = row["best_ask_price"].get_double().value();
            ticker.bid.price = row["best_bid_price"].get_double().value();
            ticker.ask.qty = row["best_ask_amount"].get_double().value();
            ticker.bid.qty = row["best_bid_amount"].get_double().value();
            relay::pass_response(node, event::ticker{});
        }

        void parse_trade(auto* node, object row, feed_data& data)
        {
            data.orig_ts = timestamp(row);
            auto& trade = *std::construct_at(&data.trade);
            trade.price = row["price"].get_double().value();
            const auto direction = row["direction"].get_string().value();
            if (direction == "buy")
                trade.side = side::buy;
            else if (direction == "sell")
                trade.side = side::sell;
            else
                throw std::invalid_argument("Unknown Deribit trade direction");
            trade.qty = row["amount"].get_double().value();
            trade.trade_id = row["trade_id"].get_string().value();
            relay::pass_response(node, event::trade{});
        }

        std::vector<std::optional<std::uint64_t>> last_change_;
    };
} // namespace nom::deribit::detail

export namespace nom::deribit
{
    template <typename Traits> class feed_parser
    {
    public:
        class context_mixin
        {
        public:
            const deribit::feed_data& feed_data() const noexcept
            {
                return feed_data_;
            }

        private:
            friend feed_parser;
            deribit::feed_data feed_data_{};
        };

        void on_response(const nom::event::market_data& record)
        {
            const auto message = parser_.parse_unpadded(record.payload).get_object().value();
            auto& data = nom::ctx(this).feed_data_;
            data.recv_ts = record.recv_ts;
            subscription_.parse(this, message, data);
        }

    private:
        simdjson::dom::parser parser_;
        detail::subscription_parser<Traits> subscription_{this};
    };
} // namespace nom::deribit
