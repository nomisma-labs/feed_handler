// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:ob_types;

import std;
import nom.market;

export namespace nom::ob
{
    // Order books can choose their representation independently of the market types.
    using price = nom::price;
    using qty = nom::qty;
    using fmt_decimal = nom::fmt_decimal;

    struct level
    {
        ob::price price{};
        ob::qty qty{};

        std::partial_ordering operator<=>(const level&) const noexcept = default;

        friend inline std::ostream& operator<<(std::ostream& os, const level& value)
        {
            write_decimal(os, value.price) << ':';
            return write_decimal(os, value.qty);
        }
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
} // namespace nom::ob
