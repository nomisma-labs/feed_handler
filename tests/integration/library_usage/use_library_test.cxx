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
        nom::symbol instrument;

        std::expected<void, std::string> validate() const
        {
            if (instrument.exchange != venue)
                return std::unexpected("Instrument and venue must match");
            return {};
        }
    };
    NOM_JCONFIG(market_config, venue, instrument)
} // namespace consumer

static_assert(nom::to_exchange("okx_perp") == nom::exchange::okx_perp);

int main(int argc, char** argv)
{
    const auto arguments = nom::jcfg::parse_config_arguments(argc, argv);
    const auto config = nom::jcfg::load_config<consumer::market_config>(arguments.options).value;
    if (config.venue != nom::exchange::okx_perp || config.instrument != nom::symbol{config.venue, "BTC-USDT-SWAP"})
        return 1;

    const nlohmann::json encoded = config;
    if (encoded.at("venue") != "okx_perp" || encoded.at("instrument") != "okx_perp.BTC-USDT-SWAP")
        return 1;

    return fmt::format("{} {}", nom::inst_id{42}, config.instrument) == "42 okx_perp.BTC-USDT-SWAP" ? 0 : 1;
}
