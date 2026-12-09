// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <base/util/compiler_workarounds.h>
#include <fmt/format.h>

export module nom.feed_handler:instrument_store;

import std;
import nom.core;
import nom.market;

namespace nom::detail
{
    using instrument_index = std::map<symbol, inst_id>;

    std::expected<void, std::string> index_instruments(std::span<const instrument> instruments, instrument_index& index)
    {
        if (instruments.size() > inst_id::invalid)
            return std::unexpected(fmt::format("At most {} instruments can be assigned IDs", inst_id::invalid));

        for (const auto& entry : instruments)
        {
            const inst_id id{static_cast<std::uint16_t>(index.size())};
            if (!index.emplace(entry.symbol, id).second)
                return std::unexpected(fmt::format("Duplicate instrument symbol {}", entry.symbol));
        }
        return {};
    }
} // namespace nom::detail

export namespace nom
{
    std::expected<void, std::string> validate_instruments(std::span<const instrument> instruments)
    {
        detail::instrument_index index;
        return detail::index_instruments(instruments, index);
    }

    template <typename Traits> struct instrument_store
    {
        class context_mixin
        {
        public:
            context_mixin()
            {
                const auto& cfg_instruments = configured_instruments();
                if (const auto result = detail::index_instruments(cfg_instruments, ids_by_symbol_); !result)
                    throw std::invalid_argument(result.error());

                instruments_.reserve(cfg_instruments.size());
                for (const auto& cfg_instrument : cfg_instruments)
                {
                    const inst_id id{static_cast<std::uint16_t>(instruments_.size())};
                    instruments_.emplace_back(cfg_instrument).id = id;
                }
            }

            const std::vector<instrument>& instruments() const noexcept
            {
                return instruments_;
            }

            const instrument& get_instrument(inst_id id) const noexcept
            {
                return instruments_[id.id];
            }

            const instrument& get_instrument(const symbol& key) const
            {
                const auto found = ids_by_symbol_.find(key);
                if (found == ids_by_symbol_.end())
                    throw std::out_of_range(fmt::format("Instrument not found: {}", key));
                return get_instrument(found->second);
            }

        private:
            // GCC 16 loses config_owner's construction order when it inlines this lookup.
            NOM_GCC16_NOINLINE const auto& configured_instruments() const noexcept
            {
                return nom::ctx<Traits>(this).cfg().instruments;
            }

            std::vector<instrument> instruments_;
            detail::instrument_index ids_by_symbol_;
        };
    };
} // namespace nom
