// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <catch2/catch_test_macros.hpp>

import std;
import nom.feed_handler;
import nom.market;

using namespace nom;

namespace
{
    instrument prepared(inst_id id, std::string_view name, double tick, double lot, double minimum)
    {
        instrument instr{{}, symbol{name}, {tick}, {lot}, {minimum}};
        REQUIRE(instr.validate().has_value());
        instr.init(id);
        return instr;
    }
} // namespace

TEST_CASE("Fixed output fits the lowest decimal at the finest instrument precision")
{
    const auto spot = prepared(0_iid, "okx_spot.BTC-USDT", std::numeric_limits<double>::denorm_min(), 1, 1);
    REQUIRE(spot.format.price_places == 324);

    std::ostringstream out;
    out << ob::fmt_decimal{std::numeric_limits<ob::price>::lowest(), spot.format.price_places};
    REQUIRE(out.good());
    CHECK(out.str() == "-9999999999999999" + std::string(369, '0') + '.' + std::string(324, '0'));
}

TEST_CASE("Manual precision must leave room for the sign, integer digit and decimal point")
{
    std::ostringstream out;
    out << ob::fmt_decimal{ob::price{-1}, 709};
    CHECK(out.fail());
    CHECK(out.str().empty());
}

TEST_CASE("Book output uses each instrument's price and quantity increments on the same stream")
{
    const auto spot = prepared(0_iid, "okx_spot.BTC-USDT", 0.1, 1e-8, 1e-5);
    const auto contract = prepared(1_iid, "okx_perp.ETH-USDT-SWAP", 0.25, 1, 1);
    ob::order_book btc{spot}, eth{contract};
    btc.bids.push_back(*btc.construct(ob::price{468146, -1}, ob::qty{2153, -8}));
    btc.asks.push_back(*btc.construct(ob::price{46815}, ob::qty{2}));
    eth.bids.push_back(*eth.construct(ob::price{15}, ob::qty{3}));
    eth.asks.push_back(*eth.construct(ob::price{1525, -2}, ob::qty{4}));

    std::ostringstream out;
    out << std::scientific << std::showpos << std::setprecision(2);
    const auto flags = out.flags();
    out << btc << '\n' << eth;
    CHECK(out.str() == "okx_spot.BTC-USDT spread:0.4 bids:46814.6:0.00002153 asks:46815.0:2.00000000\n"
                       "okx_perp.ETH-USDT-SWAP spread:0.25 bids:15.00:3 asks:15.25:4");
    CHECK(out.flags() == flags);
    CHECK(out.precision() == 2);
}

TEST_CASE("A moved one-sided book prints with its instrument's increments")
{
    const auto btc_instr = prepared(0_iid, "okx_spot.BTC-USDT", 0.005, 1e-18, 1);
    const auto eth_instr = prepared(1_iid, "okx_spot.ETH-USDT", 1, 0.01, 1);
    ob::order_book from{btc_instr}, to{eth_instr};
    from.bids.push_back(*from.construct(ob::price{100}, ob::qty{1234567890123456LL, -16}));
    to = std::move(from);

    std::ostringstream out;
    out << to;
    CHECK(out.str() == "okx_spot.BTC-USDT spread:none bids:100.000:0.123456789012345600 asks:none");
}

TEST_CASE("A standalone book uses the prepared instrument format and a single level prints without padding")
{
    const auto instr = prepared(0_iid, "okx_spot.BTC-USDT", 1e-9, 0.001, 0.01);
    ob::order_book book{instr};
    book.asks.push_back(*book.construct(ob::price{9912345678LL, -8}, ob::qty{25, -1}));

    std::ostringstream out;
    out << book << '\n' << book.asks.front();
    CHECK(out.str() == "okx_spot.BTC-USDT spread:none bids:none asks:99.123456780:2.500\n99.12345678:2.5");
}
