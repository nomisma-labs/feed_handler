// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <base/util/compiler_workarounds.h>

export module nom.feed_handler:subscription;

import std;
import nom.core;
import nom.market;

export namespace nom::detail
{
    std::expected<void, std::string> validate_channels(const auto& channels)
    {
        if (channels.empty())
            return std::unexpected("/channels must be nonempty");
        std::unordered_set<std::string_view> seen;
        for (const auto& channel : channels)
        {
            if (!seen.insert(channel).second)
                return std::unexpected("/channels: duplicate channel " + channel);
        }
        return {};
    }

    template <typename Traits> class subscription
    {
    public:
        class context_mixin
        {
        public:
            context_mixin()
            {
                auto entries = subscription::instruments(nom::ctx<Traits>(this));
                if (std::ranges::distance(entries) == 1)
                    source_ = instrument_ptr{entries.front()};
                else
                    for (const auto& entry : entries)
                        by_symbol_.emplace(entry.symbol.name, instrument_ptr{entry});
            }

            instrument_ptr feed_instrument() const noexcept
            {
                return source_;
            }

            clock::time_point current_time() const noexcept
            {
                return nom::ctx<Traits>(this).feed_data().recv_ts;
            }

        private:
            friend subscription;
            instrument_ptr source_;
            std::unordered_map<std::string_view, instrument_ptr> by_symbol_;
        };

    protected:
        // GCC 16 loses the bridge's initialization order when it inlines this lookup into the constructor.
        NOM_GCC16_NOINLINE static auto instruments(const auto& ctx)
        {
            return std::views::filter(
                ctx.instruments(), [](const instrument& entry) { return entry.symbol.exchange == Traits::exchange; });
        }

        static bool select(context_mixin& ctx, std::string_view name)
        {
            if (ctx.by_symbol_.empty())
                return ctx.source_->is_valid();
            const auto found = ctx.by_symbol_.find(name);
            if (found == ctx.by_symbol_.end())
                return false;
            ctx.source_ = found->second;
            return true;
        }

        // Only inspect the plain routing fields. The parser owns the market data payload.
        static std::string_view field(std::string_view text, std::string_view key) noexcept
        {
            const auto pos = text.find(key);
            if (pos == text.npos)
                return {};
            const auto colon = text.find_first_not_of(" \t\r\n", pos + key.size());
            if (colon == text.npos || text[colon] != ':')
                return {};
            const auto begin = text.find_first_not_of(" \t\r\n", colon + 1);
            if (begin == text.npos || text[begin] != '"')
                return {};
            const auto end = text.find('"', begin + 1);
            if (end == text.npos)
                return {};
            return text.substr(begin + 1, end - begin - 1);
        }
    };
} // namespace nom::detail
