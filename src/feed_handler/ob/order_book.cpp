// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <boost/decimal/iostream.hpp>

module nom.feed_handler;

import std;
import nom.market;
import :order_book;

namespace nom::ob
{
    std::vector<order_book> detail::make_order_books(const std::vector<instrument>& instruments)
    {
        std::vector<order_book> books;
        books.reserve(instruments.size());
        for (const auto& instrument : instruments)
            books.emplace_back(instrument);
        return books;
    }

    order_book::order_book(const instrument& source) : levels_(std::make_unique<level_pool>()), instr_ptr(source)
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
        std::swap(ts, other.ts);
        return *this;
    }

    bool order_book::operator==(const order_book& other) const noexcept
    {
        return instr_ptr->symbol == other.instr_ptr->symbol && bids == other.bids && asks == other.asks;
    }

    std::ostream& operator<<(std::ostream& os, const level& value)
    {
        return os << value.price << ':' << value.qty;
    }

    std::ostream& operator<<(std::ostream& os, const order_book& book)
    {
        const auto print_side = [&os](const order_book::side_list& levels)
        {
            if (levels.empty())
                os << "none";
            auto it = levels.begin();
            for (unsigned i = 0; i < 5 && it != levels.end(); ++i, ++it)
            {
                if (i)
                    os << '|';
                os << *it;
            }
        };

        os << book.instr_ptr->symbol << " spread:";
        if (book.asks.empty() || book.bids.empty())
            os << "none";
        else
            os << book.asks.front().price - book.bids.front().price;
        os << " bids:";
        print_side(book.bids);
        os << " asks:";
        print_side(book.asks);
        return os;
    }
} // namespace nom::ob
