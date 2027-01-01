// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:sim_ob_builder;

import std;
import nom.core;
import nom.market;
import :ob_events;
import :ob_types;
import :order_book;

export namespace nom::sim
{
    template <typename Traits> struct ob_builder
    {
        using options = nom::apply_custom_traits_t<Traits, ob::builder_traits>;

        static_assert(options::emit_ob_level_updates,
                      "Native OB builder must emit ob_level_update events for correct construction of Sim OB");

        class context_mixin
        {
        public:
            const ob::order_book& get_sim_ob(inst_id id) const
            {
                return sim_books_[id.id];
            }

            const ob::order_book& curr_sim_ob() const
            {
                return get_sim_ob(nom::ctx<Traits>(this).current_instrument()->id);
            }

        private:
            friend ob_builder;
            std::vector<ob::order_book> sim_books_ = ob::detail::make_order_books(nom::ctx<Traits>(this).instruments());
        };

        void on_response(const event::start_ob_snapshot&)
        {
            auto& book = current_book();
            book.clear();
            start_book_update(book);
        }

        void on_response(const event::start_ob_update&)
        {
            start_book_update(current_book());
        }

        template <side Side> void on_response(const event::sim::ob_level_update<Side>& update)
        {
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
            else if (update.qty != 0)
                levels.insert(next, *book_->construct(update.price, update.qty));
        }

    private:
        ob::order_book& current_book()
        {
            auto& ctx = nom::ctx(this);
            return ctx.sim_books_[ctx.current_instrument()->id.id];
        }

        void start_book_update(ob::order_book& book)
        {
            book_ = &book;
            bid_pos_ = book_->bids.begin();
            ask_pos_ = book_->asks.begin();
        }

        ob::order_book* book_{};
        ob::order_book::side_list::iterator bid_pos_, ask_pos_;
    };
} // namespace nom::sim
