// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <fmt/format.h>
#include <json_config/config.h>

import std;
import nom.json_config;
import nom.market;

namespace consumer
{
    struct market_config
    {
        nom::exchange venue{};
        nom::instrument instrument;

        std::expected<void, std::string> validate() const
        {
            if (instrument.symbol.exchange != venue)
                return std::unexpected("Instrument and venue must match");
            return {};
        }
    };
    NOM_JCONFIG(market_config, venue, instrument)
} // namespace consumer

static_assert(nom::to_exchange("okx_perp") == nom::exchange::okx_perp);
static_assert(!nom::instrument_ptr{}->is_valid());

int main(int argc, char** argv)
{
    const auto arguments = nom::jcfg::parse_config_arguments(argc, argv);
    auto loaded = nom::jcfg::load_config<consumer::market_config>(arguments.options);
    const nom::instrument_ptr contract{loaded.value.instrument};
    if (contract->is_valid() || loaded.value.venue != nom::exchange::okx_perp ||
        contract->symbol != nom::symbol{loaded.value.venue, "BTC-USDT-SWAP"})
        return 1;

    loaded.value.instrument.id = nom::inst_id{42};
    const nlohmann::json encoded = loaded.value;
    if (encoded != nom::jcfg::read_config(loaded.location))
        return 1;

    if (fmt::format("{}", contract) != "instrument_ptr{okx_perp.BTC-USDT-SWAP}")
        return 1;

    return fmt::format("{}", *contract) ==
                   "instrument{id=42 symbol=okx_perp.BTC-USDT-SWAP tick_size=0.25 lot_size=1 min_ord_size=2}"
               ? 0
               : 1;
}
