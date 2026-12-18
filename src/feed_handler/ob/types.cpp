// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <boost/decimal/charconv.hpp>

module nom.feed_handler;

import std;
import nom.market;
import :ob_types;

namespace nom::ob
{
    namespace detail
    {
        constexpr int max_integer_digits = std::numeric_limits<boost::decimal::decimal_fast64_t>::max_exponent10 + 1;
        constexpr int decimal_text_capacity = max_integer_digits + instrument_format::max_places + 2; // Sign and point.

        std::ostream& write_decimal(std::ostream& os, boost::decimal::decimal_fast64_t value, auto... places)
        {
            char text[decimal_text_capacity];
            const auto [end, error] =
                boost::decimal::to_chars(text, std::end(text), value, boost::decimal::chars_format::fixed, places...);
            if (error == std::errc{})
                return os << std::string_view(text, end);
            os.setstate(std::ios::failbit);
            return os;
        }
    } // namespace detail

    std::ostream& operator<<(std::ostream& os, const fmt_decimal& field)
    {
        // Boost.Decimal 1.92 can pad 1 or -1 past the end if the prefix leaves too little room.
        const int prefix_size = boost::decimal::signbit(field.value) ? 3 : 2;
        if (field.places > detail::decimal_text_capacity - prefix_size)
        {
            os.setstate(std::ios::failbit);
            return os;
        }
        return detail::write_decimal(os, field.value, field.places);
    }

    std::ostream& operator<<(std::ostream& os, const level& value)
    {
        detail::write_decimal(os, value.price) << ':';
        return detail::write_decimal(os, value.qty);
    }
} // namespace nom::ob
