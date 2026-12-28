// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 16
// GCC 16 crashes in nonnull_arg_p when optimizing the imported snprintf wrapper.
#include <cstdio>
#endif

#if defined(__APPLE__) && defined(__clang__) && __clang_major__ == 22
// Clang 22 needs libc++'s allocation declarations visible before importing std on macOS.
#include <new>
#endif

module nom.feed_handler;

import std;
import nom.market;
import :ob_types;
import :order_book;

namespace nom::ob
{
    namespace detail
    {
        std::vector<order_book> make_order_books(const std::vector<instrument>& instruments)
        {
            std::vector<order_book> books;
            books.reserve(instruments.size());
            for (const auto& instr : instruments)
                books.emplace_back(instr);
            return books;
        }
    } // namespace detail

    order_book::order_book(const instrument& instr) : levels_(std::make_unique<level_pool>()), instr_ptr(instr)
    {
    }
    order_book::~order_book() = default;
    order_book::order_book(order_book&& other) : order_book(*other.instr_ptr)
    {
        *this = std::move(other);
    }

    order_book& order_book::operator=(order_book&& other) noexcept
    {
        // Both sets of hooked nodes travel with their pools, including a populated destination.
        levels_.swap(other.levels_);
        bids.swap(other.bids);
        asks.swap(other.asks);
        std::swap(instr_ptr, other.instr_ptr);
        return *this;
    }

    bool order_book::operator==(const order_book& other) const noexcept
    {
        return instr_ptr->symbol == other.instr_ptr->symbol && bids == other.bids && asks == other.asks;
    }

    std::ostream& operator<<(std::ostream& os, const order_book& book)
    {
        const auto& format = book.instr_ptr->format;
        const auto print_side = [&os, &format](const order_book::side_list& levels)
        {
            if (levels.empty())
                os << "none";
            auto it = levels.begin();
            for (unsigned i = 0; i < 5 && it != levels.end(); ++i, ++it)
            {
                if (i)
                    os << '|';
                os << fmt_decimal{it->price, format.price_places} << ':' << fmt_decimal{it->qty, format.qty_places};
            }
        };

        os << book.instr_ptr->symbol << " spread:";
        if (book.asks.empty() || book.bids.empty())
            os << "none";
        else
            os << fmt_decimal{book.asks.front().price - book.bids.front().price, format.price_places};
        os << " bids:";
        print_side(book.bids);
        os << " asks:";
        print_side(book.asks);
        return os;
    }
} // namespace nom::ob
