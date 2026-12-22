// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 16
// GCC 16 crashes in nonnull_arg_p when optimizing the imported snprintf wrapper.
#include <cstdio>
#endif

#include <boost/decimal/charconv.hpp>

export module nom.feed_handler:native_feed;

import std;
import nom.core;
import nom.market;
import :events;
import :ob_types;
import :order_book;
import :traits;

export namespace nom::detail
{
    template <typename Number> struct native_feed_data
    {
        clock::time_point recv_ts, orig_ts;

        struct quote
        {
            Number price, qty;
        };
        struct ticker_quotes
        {
            quote bid, ask;
        };
        struct trade_fields
        {
            Number price, qty;
            std::string_view trade_id;
            nom::side side;
        };

        // Text fields borrow parser storage for the duration of the callback.
        union
        {
            quote level{};
            ticker_quotes ticker;
            trade_fields trade;
        };
    };

    namespace native_event
    {
        struct start_snapshot : distinct_event_tag
        {
        };

        struct start_depth_update : distinct_event_tag
        {
        };

        struct finish_depth_update
        {
        };

        template <nom::side Side> struct level
        {
        };

        struct ticker : distinct_event_tag
        {
        };

        struct trade : distinct_event_tag
        {
        };
    } // namespace native_event

    template <typename Traits> struct native_ob_builder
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
                return get_native_ob(nom::ctx<Traits>(this).feed_instrument()->id);
            }

        private:
            friend native_ob_builder;

            // A nested feed writes directly to the parent assembly's books, indexed by the same instrument IDs.
            using storage = std::
                conditional_t<options::shared_native_books, std::span<ob::order_book>, std::vector<ob::order_book>>;
            storage native_books_ = [this]
            {
                auto& ctx = nom::ctx<Traits>(this);
                if constexpr (options::shared_native_books)
                    return ctx.shared_native_books();
                else
                    return ob::detail::make_order_books(ctx.instruments());
            }();
        };

        void on_response(const native_event::start_snapshot&)
        {
            auto& book = current_book();
            book.clear();
            start_book_update(book);
            if constexpr (options::emit_sim_ob_update_events)
                relay::pass_response(this, nom::event::sim::start_ob_snapshot{});
        }

        void on_response(const native_event::start_depth_update&)
        {
            start_book_update(current_book());
            if constexpr (options::emit_sim_ob_update_events)
                relay::pass_response(this, nom::event::sim::start_ob_update{});
        }

        template <nom::side Side> void on_response(const native_event::level<Side>&)
        {
            const auto& level = nom::ctx(this).feed_data().level;
            const auto update = parse_level(level.price, level.qty);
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
                relay::pass_response(this, nom::event::sim::ob_level_update<Side>{update});
        }

        void on_response(const native_event::finish_depth_update&)
        {
            relay::pass_response(this, nom::event::finish_ob_update{});
        }

        void on_response(const native_event::ticker&)
        {
            const auto& raw = nom::ctx(this).feed_data().ticker;
            ticker_.bid = parse_level(raw.bid.price, raw.bid.qty);
            ticker_.ask = parse_level(raw.ask.price, raw.ask.qty);
            relay::pass_response(this, std::as_const(ticker_));
        }

        void on_response(const native_event::trade&)
        {
            const auto& raw = nom::ctx(this).feed_data().trade;
            const auto level = parse_level(raw.price, raw.qty);
            trade_.price = level.price;
            trade_.qty = level.qty;
            trade_.trade_id = raw.trade_id;
            trade_.side = raw.side;
            relay::pass_response(this, std::as_const(trade_));
        }

    private:
        ob::order_book& current_book()
        {
            auto& ctx = nom::ctx(this);
            return ctx.native_books_[ctx.feed_instrument()->id.id];
        }

        void start_book_update(ob::order_book& book)
        {
            book_ = &book;
            bid_pos_ = book_->bids.begin();
            ask_pos_ = book_->asks.begin();
        }

        static ob::level parse_level(double price, double amount)
        {
            if (amount < 0)
                throw std::invalid_argument("Negative feed quantity");
            return {ob::price{price}, ob::qty{amount}};
        }

        static ob::level parse_level(std::string_view price, std::string_view qty)
        {
            const auto parse = [](std::string_view text, auto& value)
            {
                const auto end = text.data() + text.size();
                const auto [ptr, ec] = boost::decimal::from_chars(text.data(), end, value);
                return ec == std::errc{} && ptr == end && isfinite(value);
            };
            ob::level level;
            if (!parse(price, level.price) || !parse(qty, level.qty) || level.qty < 0)
                throw std::invalid_argument(std::format("Invalid price or quantity '{}' x '{}'", price, qty));
            return level;
        }

        ob::order_book* book_{};
        ob::order_book::side_list::iterator bid_pos_, ask_pos_;
        nom::event::ticker ticker_;
        nom::event::trade trade_;
    };
} // namespace nom::detail
