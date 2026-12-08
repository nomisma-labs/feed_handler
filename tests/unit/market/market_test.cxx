// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <catch2/catch_test_macros.hpp>
#include <json_config/config.h>

import std;
import nom.json_config;
import nom.market;

using namespace nom;

namespace
{
    struct subscription_config
    {
        cfg_optional<exchange> venue;
        cfg_vector<symbol> symbols;
    };

    NOM_JCONFIG(subscription_config, venue, symbols)
} // namespace

static_assert(to_exchange("binance_spot") == exchange::binance_spot);
static_assert(to_exchange("bithumb_spot") == exchange::invalid); // Same hash slot as binance_spot.
static_assert(to_exchange("") == exchange::invalid);
static_assert(inst_id{} == 65535_iid);

TEST_CASE("A default symbol carries the invalid exchange and name")
{
    const symbol instrument;
    CHECK(instrument.exchange == exchange::invalid);
    CHECK(instrument.name == "INVALID");
}

TEST_CASE("Symbols split at the first dot and preserve the instrument name")
{
    const symbol instrument{"okx_perp.BTC.USD"};
    CHECK(instrument.exchange == exchange::okx_perp);
    CHECK(instrument.name == "BTC.USD");
    CHECK(instrument == symbol{exchange::okx_perp, "BTC.USD"});
    CHECK_THROWS_AS(symbol{"bithumb_spot.BTC"}, std::invalid_argument);
    CHECK_THROWS_AS(symbol{"BTC"}, std::invalid_argument);
    CHECK_THROWS_AS(symbol{"okx_perp."}, std::invalid_argument);
    CHECK_THROWS_AS((symbol{exchange::okx_perp, ""}), std::invalid_argument);
}

TEST_CASE("Serializing a symbol requires a valid exchange and a nonempty name")
{
    symbol instrument{exchange::okx_perp, "BTC.USD"};
    instrument.name.clear();
    CHECK_THROWS_AS(nlohmann::json(instrument), std::invalid_argument);
    CHECK_THROWS_AS(nlohmann::json(symbol{}), std::invalid_argument);

    const symbol unknown{static_cast<exchange>(65535), "BTC.USD"};
    CHECK_THROWS_AS(nlohmann::json(unknown), std::invalid_argument);
}

TEST_CASE("Instrument IDs print their numeric value or the invalid sentinel")
{
    std::ostringstream output;
    output << 0_iid << ' ' << 65534_iid << ' ' << inst_id{};
    CHECK(output.str() == "0 65534 INVALID");
}

TEST_CASE("Configuration fields accept exchange names and qualified symbols")
{
    using nlohmann::json;
    const json document{{"venue", "okx_perp"}, {"symbols", {"okx_perp.BTC.USD", "binance_spot.BTCUSDT"}}};
    const auto config = document.get<subscription_config>();
    REQUIRE(config.venue == exchange::okx_perp);
    REQUIRE(config.symbols ==
            cfg_vector<symbol>{symbol{exchange::okx_perp, "BTC.USD"}, symbol{exchange::binance_spot, "BTCUSDT"}});
    CHECK(json(config) == document);

    auto bad = document;
    for (const auto& value : {json("unknown"), json("invalid"), json("OKX_PERP"), json(2)})
    {
        bad["venue"] = value;
        CHECK_THROWS_AS(bad.get<subscription_config>(), json::type_error);
    }
    CHECK_THROWS_AS(json(exchange::invalid), json::type_error);
    bad = document;
    bad["symbols"][0] = "okx_perp.";
    CHECK_THROWS_AS(bad.get<subscription_config>(), std::invalid_argument);
}
