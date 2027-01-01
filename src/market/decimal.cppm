// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <boost/decimal/charconv.hpp>

export module nom.market:decimal;

import std;

export namespace nom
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

    // Use fixed notation without padding to an instrument's display precision.
    std::ostream& write_decimal(std::ostream& os, boost::decimal::decimal_fast64_t value);

    // Exchange-specific syntax checks belong in the feed parser. Boost.Decimal can consume the whole
    // field and still read "." as zero or "1e+" as one.
    inline bool parse_finite_decimal(std::string_view text, boost::decimal::decimal_fast64_t& value) noexcept
    {
        const auto end = text.data() + text.size();
        const auto [ptr, ec] = boost::decimal::from_chars(text.data(), end, value);
        return ec == std::errc{} && ptr == end && isfinite(value);
    }

    inline bool parse_nonnegative_quantity(std::string_view text, qty& quantity) noexcept
    {
        return parse_finite_decimal(text, quantity) && quantity >= 0;
    }
} // namespace nom
