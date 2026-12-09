// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <boost/decimal/charconv.hpp>
#include <spd_logger/logging.h>

export module nom.feed_handler:okx_ob_builder;

import std;
import nom.core;
import nom.market;
import :ob_events;
import :okx_feed_events;
import :order_book;

export namespace nom::okx
{
    template <typename Traits> struct ob_builder
    {
        using relay = ::nom::relay<Traits>;
        using options = nom::apply_custom_traits_t<Traits, ob::builder_traits>;

        class context_mixin
        {
        public:
            const ob::order_book& get_native_ob(inst_id id) const
            {
                return native_books_[id.id];
            }

            const ob::order_book& curr_native_ob() const
            {
                return get_native_ob(nom::ctx<Traits>(this).current_instrument()->id);
            }

        private:
            friend ob_builder;

            std::vector<ob::order_book> native_books_ =
                ob::detail::make_order_books(nom::ctx<Traits>(this).instruments());
        };

        void on_response(const event::start_snapshot&)
        {
            auto& book = current_book();
            book.clear();
            if constexpr (options::emit_sim_ob_update_events)
                relay::pass_response(this, nom::event::sim::ob_reset{});
            start_book_update(book);
        }

        void on_response(const event::start_depth_update&)
        {
            start_book_update(current_book());
        }

        template <nom::side Side> void on_response(const event::level<Side>&)
        {
            const auto& level = nom::ctx(this).okx_feed_data().level;
            std::conditional_t<options::emit_sim_ob_update_events, nom::event::sim::ob_level_update<Side>, ob::level>
                update;
            if (!parse_finite_decimal(level.price, update.price) || !parse_nonnegative_quantity(level.qty, update.qty))
            {
                LERROR("OKX {} invalid {} level price='{}' qty='{}'",
                       book_->instr_ptr->symbol,
                       Side == side::buy ? "bid" : "ask",
                       level.price,
                       level.qty);
                return;
            }

            auto& next = Side == side::buy ? bid_pos_ : ask_pos_;
            auto& levels = book_->side<Side>();
            const ob::side_order<Side> better;
            // Repeated or out-of-order prices can fall behind the cursor.
            if (next != levels.begin() && !better(std::prev(next)->price, update.price))
                next = levels.begin();
            while (next != levels.end() && better(next->price, update.price))
                ++next;

            if (next != levels.end() && next->price == update.price)
            {
                if (update.qty == 0)
                    next = levels.erase_and_dispose(next, [this](ob::level_node* node) { book_->destroy(node); });
                else
                {
                    next->qty = update.qty;
                    ++next;
                }
            }
            else
            {
                if (update.qty == 0)
                    return;
                levels.insert(next, *book_->construct(update.price, update.qty));
            }

            if constexpr (options::emit_sim_ob_update_events)
                relay::pass_response(this, update);
        }

        void on_response(const event::finish_depth_update&)
        {
            relay::pass_response(this, nom::event::finish_ob_update{});
        }

        void on_response(const event::ticker&)
        {
            const auto& data = nom::ctx(this).okx_feed_data();
            if (!parse_ticker_quote("bid", data.ticker.bid, ticker_.bid) ||
                !parse_ticker_quote("ask", data.ticker.ask, ticker_.ask))
                return;
            ticker_.received_at = data.received_at;
            ticker_.exchange_time = data.exchange_time;
            relay::pass_response(this, std::as_const(ticker_));
        }

        void on_response(const event::trade&)
        {
            const auto& data = nom::ctx(this).okx_feed_data();
            const auto& raw = data.trade;
            if (!parse_finite_decimal(raw.price, trade_.price) || !parse_nonnegative_quantity(raw.qty, trade_.qty))
            {
                LERROR("OKX {} invalid trade id='{}' price='{}' qty='{}'",
                       nom::ctx(this).current_instrument()->symbol,
                       raw.trade_id,
                       raw.price,
                       raw.qty);
                return;
            }
            trade_.received_at = data.received_at;
            trade_.exchange_time = data.exchange_time;
            trade_.trade_id = raw.trade_id;
            trade_.side = raw.side;
            relay::pass_response(this, std::as_const(trade_));
        }

    private:
        ob::order_book& current_book()
        {
            auto& context = nom::ctx(this);
            return context.native_books_[context.current_instrument()->id.id];
        }

        void start_book_update(ob::order_book& book)
        {
            const auto& data = nom::ctx(this).okx_feed_data();
            book_ = &book;
            book_->ts = data.received_at;
            bid_pos_ = book_->bids.begin();
            ask_pos_ = book_->asks.begin();
            if constexpr (options::emit_sim_ob_update_events)
                relay::pass_response(this, nom::event::sim::start_ob_update{data.received_at, data.exchange_time});
        }

        // Assume OKX-formatted price and quantity strings. Boost.Decimal can consume the entire field
        // and still read "." as zero or "1e+" as one. A "." quantity would delete a resting level.
        // Any checks for exchange-specific numeric syntax belong in the feed parser.
        static bool parse_finite_decimal(std::string_view text, auto& value) noexcept
        {
            const auto end = text.data() + text.size();
            const auto [ptr, ec] = boost::decimal::from_chars(text.data(), end, value);
            return ec == std::errc{} && ptr == end && isfinite(value);
        }

        static bool parse_nonnegative_quantity(std::string_view text, ob::qty& quantity) noexcept
        {
            return parse_finite_decimal(text, quantity) && quantity >= 0;
        }

        bool parse_ticker_quote(std::string_view side_name, const feed_data::quote& raw, ob::level& level)
        {
            if (parse_finite_decimal(raw.price, level.price) && parse_nonnegative_quantity(raw.qty, level.qty))
                return true;
            LERROR("OKX {} invalid ticker {} price='{}' qty='{}'",
                   nom::ctx(this).current_instrument()->symbol,
                   side_name,
                   raw.price,
                   raw.qty);
            return false;
        }

        ob::order_book* book_{};
        ob::order_book::side_list::iterator bid_pos_, ask_pos_;
        nom::event::ticker ticker_;
        nom::event::trade trade_;
    };
} // namespace nom::okx
