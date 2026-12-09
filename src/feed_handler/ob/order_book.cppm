// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <boost/decimal/decimal_fast64_t.hpp>
#include <boost/intrusive/list.hpp>
#include <boost/intrusive/list_hook.hpp>
#include <boost/pool/object_pool.hpp>

export module nom.feed_handler:order_book;

import std;
import nom.core;
import nom.market;

export namespace nom::ob
{
    // Both types have 16 significant decimal digits. At a large price or quantity, an unusually fine
    // tick or lot can make adjacent values round to the same number. OKX BTC-USDT spot (2026-12-12)
    // uses a 0.1 USDT tick and a 0.00000001 BTC lot. Even at 10,000,000 USDT the next tick,
    // 10,000,000.1, needs only nine digits. Below 100,000,000 BTC every lot is representable.
    using price = boost::decimal::decimal_fast64_t;
    using qty = boost::decimal::decimal_fast64_t;

    struct level
    {
        ob::price price{};
        ob::qty qty{};

        std::partial_ordering operator<=>(const level&) const noexcept = default;
        friend std::ostream& operator<<(std::ostream& os, const level& value);
    };

    template <nom::side SideV> struct side_order;

    template <> struct side_order<nom::side::buy> : std::greater<price>
    {
        static bool compare(const price& lhs, const price& rhs) noexcept
        {
            return lhs > rhs;
        }
    };

    template <> struct side_order<nom::side::sell> : std::less<price>
    {
        static bool compare(const price& lhs, const price& rhs) noexcept
        {
            return lhs < rhs;
        }
    };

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

        explicit order_book(const instrument& source);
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
