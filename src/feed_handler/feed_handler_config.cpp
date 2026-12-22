// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 16
// GCC 16 crashes in nonnull_arg_p when optimizing the imported snprintf wrapper.
#include <cstdio>
#endif

module nom.feed_handler;

import std;
import nom.market;
import :feed_handler_config;

namespace nom
{
    std::expected<void, std::string> feed_handler_config::validate(std::span<const instrument> instruments) const
    {
        for (const auto exchange : feeds | std::views::keys)
        {
            if (std::ranges::none_of(instruments,
                                     [exchange](const instrument& entry) { return entry.symbol.exchange == exchange; }))
                return std::unexpected(std::format("/{}: no matching instruments", enum_to_string(exchange)));
        }
        return {};
    }
} // namespace nom
