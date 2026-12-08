// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <base/util/enum.h>
#include <json_config/config.h>

export module nom.market:exchange;

import std;

// Append entries to preserve existing enum values.
#define NOM_MARKET_EXCHANGE_LIST(ENTRY)                                                                                \
    ENTRY(okx_spot), ENTRY(okx_perp), ENTRY(binance_spot), ENTRY(binance_perp), ENTRY(bitflyer_spot),                  \
        ENTRY(bitget_spot), ENTRY(bitget_perp), ENTRY(bybit_spot), ENTRY(bybit_perp), ENTRY(coinbase_spot),            \
        ENTRY(coinbase_perp), ENTRY(crypto_com_spot), ENTRY(crypto_com_perp), ENTRY(deribit_spot),                     \
        ENTRY(deribit_perp), ENTRY(gate_spot), ENTRY(gate_perp), ENTRY(htx_spot), ENTRY(htx_perp),                     \
        ENTRY(hyperliquid_spot), ENTRY(hyperliquid_perp), ENTRY(kraken_spot), ENTRY(kraken_perp), ENTRY(kucoin_spot),  \
        ENTRY(kucoin_perp), ENTRY(lbank_spot), ENTRY(lbank_perp), ENTRY(mexc_spot), ENTRY(mexc_perp),                  \
        ENTRY(upbit_spot), ENTRY(xt_spot), ENTRY(xt_perp)

#define NOM_MARKET_EXCHANGE_NAME(name) name
#define NOM_MARKET_EXCHANGES NOM_MARKET_EXCHANGE_LIST(NOM_MARKET_EXCHANGE_NAME)
#define NOM_MARKET_EXCHANGE_CONFIG_ENTRY(name) {exchange::name, #name}

export namespace nom
{
    NOM_ENUM(exchange, std::uint16_t, invalid, NOM_MARKET_EXCHANGES)
    NOM_JCONFIG_ENUM(exchange, {NOM_MARKET_EXCHANGE_LIST(NOM_MARKET_EXCHANGE_CONFIG_ENTRY)})

    constexpr exchange to_exchange(std::string_view name) noexcept
    {
        constexpr std::size_t slot_count = 64;
        static constexpr auto hash = [](std::string_view key)
        {
            // This is a perfect hash for NOM_MARKET_EXCHANGES. The static_assert below catches new collisions.
            const auto second_char = static_cast<unsigned char>(key[1]);
            const auto is_perp = key.back() == 'p';
            return ((3 * key.size()) ^ (2 * second_char) ^ is_perp) % slot_count;
        };

        static constexpr auto table = []
        {
            using enum exchange;
            struct entry
            {
                std::string_view name;
                exchange value;
            };
            std::array<entry, slot_count> slots{};
            for (auto value : {NOM_MARKET_EXCHANGES})
            {
                const auto key = enum_to_string(value);
                slots[hash(key)] = {key, value};
            }
            return slots;
        }();

        if (name.size() < 2)
            return exchange::invalid;
        const auto& slot = table[hash(name)];
        return slot.name == name ? slot.value : exchange::invalid;
    }

    static_assert(
        []
        {
            using enum exchange;
            for (auto value : {NOM_MARKET_EXCHANGES})
                if (to_exchange(enum_to_string(value)) != value)
                    return false;
            return true;
        }(),
        "Every exchange name must round-trip through to_exchange; check for hash collisions");
} // namespace nom
