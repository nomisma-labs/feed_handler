// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <boost/intrusive/list.hpp>
#include <boost/intrusive/list_hook.hpp>
#include <boost/pool/object_pool.hpp>

export module nom.feed_handler:order_book;

import std;
import nom.core;
import nom.market;
import :ob_types;

export namespace nom::ob
{
    struct level_node : boost::intrusive::list_base_hook<>, level
    {
        level_node() = default;
        inline level_node(const ob::price& p, const ob::qty& q) noexcept : level{p, q}
        {
        }
    };

    class order_book
    {
        // Destroy the lists first so every hook is unlinked before the pool destroys its nodes.
        using level_pool = boost::object_pool<level_node>;
        std::unique_ptr<level_pool> levels_;

    public:
        using level = level_node;
        using side_list = boost::intrusive::list<level, boost::intrusive::constant_time_size<true>>;

        explicit order_book(const instrument& instr);
        order_book(const instrument&&) = delete;
        ~order_book();

        order_book(const order_book&) = delete;
        order_book& operator=(const order_book&) = delete;
        order_book(order_book&& other);
        order_book& operator=(order_book&& other) noexcept;

        instrument_ptr instr_ptr;
        clock::time_point ts{};
        side_list bids, asks;

        inline level* construct(const ob::price& price, const ob::qty& qty)
        {
            if (auto* node = levels_->construct(price, qty))
                return node;
            throw std::bad_alloc{};
        }

        // Unlink the level from its side before returning it to this book's pool.
        inline void destroy(level* node) noexcept
        {
            levels_->destroy(node);
        }

        inline void clear() noexcept
        {
            const auto dispose = [this](level* node) { destroy(node); };
            bids.clear_and_dispose(dispose);
            asks.clear_and_dispose(dispose);
        }

        template <nom::side SideV> auto& side(this auto& book) noexcept
        {
            static_assert(SideV == nom::side::buy || SideV == nom::side::sell);
            if constexpr (SideV == nom::side::buy)
                return book.bids;
            else
                return book.asks;
        }

        bool operator==(const order_book& other) const noexcept;
        friend std::ostream& operator<<(std::ostream& os, const order_book& book);
    };

    namespace detail
    {
        std::vector<order_book> make_order_books(const std::vector<instrument>& instruments);
    }
} // namespace nom::ob
