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
static_assert(!is_config_member<inst_id>);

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

TEST_CASE("Instruments compare by ID alone")
{
    static_assert(std::three_way_comparable<instrument, std::strong_ordering>);
    const instrument first{42_iid, symbol{"okx_perp.BTC.USD"}, {0.25}, {1}, {2}};
    const instrument revised{42_iid, symbol{"binance_spot.ETHUSDT"}, {0.5}, {3}, {4}};
    auto next = first;
    next.id = 43_iid;

    CHECK(first == revised);
    CHECK((first <=> revised) == std::strong_ordering::equal);
    CHECK(first != next);
    CHECK(first < next);
    CHECK(next > first);
}

TEST_CASE("Instrument validity follows the ID")
{
    instrument contract;
    CHECK_FALSE(contract.is_valid());
    CHECK(contract.symbol == symbol{});
    CHECK(contract.tick_size.get() == 0.0);
    CHECK(contract.lot_size.get() == 0.0);
    CHECK(contract.min_ord_size.get() == 0.0);
    contract.id = 0_iid;
    CHECK(contract.is_valid());
    contract.id = 65534_iid;
    CHECK(contract.is_valid());
}

TEST_CASE("Default instrument pointers share the invalid instrument and can be rebound")
{
    static_assert(std::is_const_v<std::remove_reference_t<decltype(instrument::invalid)>>);
    instrument_ptr handle;
    const instrument_ptr other;
    CHECK(&*handle == &instrument::invalid);
    CHECK(&*other == &*handle);
    CHECK_FALSE(handle->is_valid());

    const instrument live{42_iid, symbol{"okx_perp.BTC.USD"}, {0.25}, {1}, {2}};
    handle = instrument_ptr{live};
    CHECK(&*handle == &live);
    CHECK(&*other == &instrument::invalid);
}

TEST_CASE("Instrument pointers refer to existing instruments and compare by ID")
{
    static_assert(std::three_way_comparable_with<instrument_ptr, instrument, std::strong_ordering>);
    static_assert(!std::constructible_from<instrument_ptr, std::nullptr_t>);
    static_assert(!std::constructible_from<instrument_ptr, instrument&&>);
    static_assert(!std::constructible_from<instrument_ptr, const instrument&&>);

    const instrument first{42_iid, symbol{"okx_perp.BTC.USD"}, {0.25}, {1}, {2}};
    auto second = first;
    const instrument_ptr original{first};
    instrument_ptr other{second};
    static_assert(std::same_as<decltype(*other), const instrument&>);
    static_assert(std::same_as<decltype(other.operator->()), const instrument*>);
    CHECK(&*original == &first);
    std::ostringstream output;
    output << original;
    CHECK(output.str() == "instrument_ptr{okx_perp.BTC.USD}");
    CHECK(other == original);
    CHECK(original == second);
    CHECK(second == original);

    second.id = 43_iid;
    CHECK(other->id == 43_iid);
    CHECK(original < other);
    CHECK((first <=> other) == std::strong_ordering::less);
    CHECK((other <=> first) == std::strong_ordering::greater);
    auto copy = original;
    copy = other;
    CHECK(&copy.get() == &second);
    CHECK(&original.get() == &first);
}

TEST_CASE("Instrument configuration leaves the ID and format to storage")
{
    using nlohmann::json;
    const json fields{{"symbol", "okx_perp.BTC.USD"}, {"tick_size", 0.25}, {"lot_size", 1}, {"min_ord_size", 2}};
    auto input = fields;
    input["id"] = 7;
    input["format"] = {{"price_places", 7}, {"qty_places", 8}};
    auto contract = input.get<instrument>();
    CHECK(contract.validate().has_value());
    CHECK_FALSE(contract.is_valid());
    CHECK(contract.format.price_places == 0);
    CHECK(contract.format.qty_places == 0);
    contract.init(42_iid);
    input.get_to(contract);
    CHECK(contract.id == 42_iid);
    CHECK(contract.format.price_places == 2);
    CHECK(contract.format.qty_places == 0);
    CHECK(json(contract) == fields);
}

TEST_CASE("Instrument validation requires a finite positive tick, lot and minimum order size")
{
    const symbol btc{"okx_spot.BTC-USDT"};
    for (double value : {0.0, -1.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()})
    {
        CAPTURE(value);
        const instrument bad_tick{{}, btc, {value}, {1}, {2}};
        const instrument bad_lot{{}, btc, {0.1}, {value}, {2}};
        const instrument bad_minimum{{}, btc, {0.1}, {1}, {value}};
        CHECK_FALSE(bad_tick.validate().has_value());
        CHECK_FALSE(bad_lot.validate().has_value());
        CHECK_FALSE(bad_minimum.validate().has_value());
    }
}

TEST_CASE("Instrument format derives price and quantity places from the tick and lot sizes")
{
    const instrument spot{{}, symbol{"okx_spot.BTC-USDT"}, {0.1}, {1e-8}, {1e-5}};
    const instrument_format btc{spot};
    CHECK(btc.price_places == 1);
    CHECK(btc.qty_places == 8);

    const instrument contract{{}, symbol{"okx_perp.ETH-USDT-SWAP"}, {0.25}, {1}, {1}};
    const instrument_format eth{contract};
    CHECK(eth.price_places == 2);
    CHECK(eth.qty_places == 0);
}

TEST_CASE("Instrument configuration requires a symbol and three finite sizes")
{
    using nlohmann::json;
    const instrument contract{42_iid, symbol{"okx_perp.BTC.USD"}, {0.25}, {1}, {2}};
    const json document = contract;
    for (const auto* key : {"symbol", "tick_size", "lot_size", "min_ord_size"})
    {
        auto incomplete = document;
        incomplete.erase(key);
        CHECK_THROWS_AS(incomplete.get<instrument>(), json::out_of_range);
    }

    auto malformed = document;
    malformed["min_ord_size"] = true;
    CHECK_THROWS_AS(malformed.get<instrument>(), json::type_error);

    auto nonfinite = contract;
    nonfinite.tick_size.get() = std::numeric_limits<double>::infinity();
    CHECK_THROWS_AS(json(nonfinite), json::out_of_range);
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
