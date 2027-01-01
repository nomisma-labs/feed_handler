// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <base/util/compiler_workarounds.h>
#include <fmt/format.h>

export module nom.market:instrument_store;

import std;
import nom.assembly;
import :inst_id;
import :instrument;
import :symbol;

export namespace nom
{
    std::expected<void, std::string> validate_instruments(std::span<const instrument> instruments)
    {
        if (instruments.size() > inst_id::invalid)
            return std::unexpected(fmt::format("At most {} instruments can be assigned IDs", inst_id::invalid));

        std::set<symbol> symbols;
        for (const auto& instr : instruments)
        {
            if (const auto result = instr.validate(); !result)
                return std::unexpected(fmt::format("{}{}", instr.symbol, result.error()));
            if (!symbols.insert(instr.symbol).second)
                return std::unexpected(fmt::format("Duplicate instrument symbol {}", instr.symbol));
        }
        return {};
    }

    template <typename Traits> struct instrument_store
    {
        class context_mixin
        {
        public:
            context_mixin()
            {
                const auto& configured = configured_instruments();
                if (const auto result = validate_instruments(configured); !result)
                    throw std::invalid_argument(result.error());
                prepare_instruments(configured);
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

            void prepare_instruments(std::span<const instrument> configured)
            {
                instruments_.reserve(configured.size());
                for (const auto& instr : configured)
                {
                    const inst_id id{static_cast<std::uint16_t>(instruments_.size())};
                    instruments_.emplace_back(instr).init(id);
                    ids_by_symbol_.emplace(instr.symbol, id);
                }
            }

            std::vector<instrument> instruments_;
            std::map<symbol, inst_id> ids_by_symbol_;
        };
    };
} // namespace nom
