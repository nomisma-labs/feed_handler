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
        for (const auto& [exchange, feed] : feeds)
        {
            if (const auto result = feed.validate(); !result)
                return std::unexpected(std::format("/{}{}", enum_to_string(exchange), result.error()));
            if (std::ranges::none_of(instruments,
                                     [exchange](const instrument& entry) { return entry.symbol.exchange == exchange; }))
                return std::unexpected(std::format("/{}: no matching instruments", enum_to_string(exchange)));
        }
        return {};
    }

    std::expected<void, std::string> okx::feed_config::validate() const
    {
        if (*connection->heartbeat_sec >= 30)
            return std::unexpected("/connection/heartbeat_sec must be 0 (disabled) or 1..29");
        if (channels->empty())
            return std::unexpected("/channels must be nonempty");
        std::unordered_set<std::string_view> seen;
        for (const auto& channel : *channels)
        {
            if (!seen.insert(channel).second)
                return std::unexpected("/channels: duplicate channel " + channel);
        }
        return {};
    }
} // namespace nom
