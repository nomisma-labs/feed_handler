// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <boost/decimal/decimal_fast64_t.hpp>

export module nom.feed_handler:ob_types;

import std;
import nom.market;

export namespace nom::ob
{
    // Both types have 16 significant decimal digits. At a large price or quantity, an unusually fine
    // tick or lot can make adjacent values round to the same number. OKX BTC-USDT spot (2026-12-12)
    // uses a 0.1 USDT tick and a 0.00000001 BTC lot. Even at 10,000,000 USDT the next tick,
    // 10,000,000.1, needs only nine digits. Below 100,000,000 BTC every lot is representable.
    using price = boost::decimal::decimal_fast64_t;
    using qty = boost::decimal::decimal_fast64_t;

    struct fmt_decimal
    {
        boost::decimal::decimal_fast64_t value;
        int places;

        friend std::ostream& operator<<(std::ostream& os, const fmt_decimal& field);
    };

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
} // namespace nom::ob
