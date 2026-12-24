// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <catch2/catch_test_macros.hpp>

import std;
import nom.app;
import nom.core;
import nom.feed_handler;
import nom.market;
import nom.md;

namespace
{
    using namespace nom;

    static_assert(std::derived_from<crypto_com::event::start_depth_update, distinct_event_tag>);

    constexpr inst_id btc{0}, eth{1};

    template <typename Traits> struct observer
    {
        struct context_mixin
        {
            instrument_ptr instr;
            std::string events;

            instrument_ptr feed_instrument() const noexcept
            {
                return instr;
            }

            instrument_ptr current_instrument() const noexcept
            {
                return instr;
            }
        };

        void on_response(const event::start_ob_snapshot& start)
        {
            auto& ctx = nom::ctx(this);
            CHECK(ctx.curr_native_ob() == ctx.curr_sim_ob());
            ctx.events += 'S';
            relay<Traits>::pass_response(this, start);
        }

        void on_response(const event::start_ob_update& start)
        {
            auto& ctx = nom::ctx(this);
            CHECK(ctx.curr_native_ob() == ctx.curr_sim_ob());
            ctx.events += 'U';
            relay<Traits>::pass_response(this, start);
        }

        template <side Side> void on_response(const event::sim::ob_level_update<Side>& update)
        {
            ctx(this).events += Side == side::buy ? 'B' : 'A';
            relay<Traits>::pass_response(this, update);
        }

        void on_response(const event::finish_ob_update&)
        {
            auto& ctx = nom::ctx(this);
            CHECK(ctx.curr_native_ob() == ctx.curr_sim_ob());
            ctx.events += 'F';
        }

        void on_response(const auto&)
        {
            FAIL("Unexpected event during Crypto.com book update");
        }
    };

    struct feed : assembly<feed,
                           config_owner,
                           instrument_store,
                           ob::sim_ob_builder,
                           observer,
                           crypto_com::ob_builder,
                           crypto_com::feed_parser>
    {
        struct custom_traits : ob::builder_traits
        {
            static constexpr bool emit_ob_level_updates = true;
        };

        struct config
        {
            cfg_vector<instrument> instruments{
                {{}, symbol{"crypto_com_spot.BTC_USDT"}, {0.01}, {0.00001}, {0.00001}},
                {{}, symbol{"crypto_com_spot.ETH_USDT"}, {0.01}, {0.0001}, {0.0001}},
            };

            std::expected<void, std::string> validate() const
            {
                return validate_instruments(instruments);
            }
        };
    };

    void deliver(relay<feed>& pipeline, inst_id id, std::string_view channel, std::string_view rows)
    {
        auto& ctx = pipeline.ctx();
        ctx.instr = instrument_ptr{ctx.get_instrument(id)};
        const auto message = std::format(R"({{"result":{{"channel":"{}","data":[{}]}}}})", channel, rows);
        pipeline.respond(event::market_data{clock::from_ts(123456), message});
    }

    TEST_CASE("Crypto.com applies absolute quantities and zero-size deletes to the current book")
    {
        relay<feed> pipeline{feed::config{}};
        const auto& ctx = pipeline.ctx();
        deliver(pipeline,
                btc,
                "book",
                R"({"t":1,"u":408402523454976,"bids":[["100","2","1"],["99","3","1"]],)"
                R"("asks":[["102","4","1"],["103","5","1"]]})");
        deliver(pipeline,
                btc,
                "book.update",
                R"({"t":2,"pu":408402523454976,"u":408402523503648,"update":)"
                R"({"bids":[["100","0","0"],["101","1","1"]],"asks":[["103","6","1"]]}})");
        CHECK(ctx.events == "SBBAAFUBBAF");
        const auto& book = ctx.curr_native_ob();
        REQUIRE(book.bids.size() == 2);
        CHECK(book.bids.front().price == 101);
        CHECK(book.bids.back().price == 99);
        REQUIRE(book.asks.size() == 2);
        CHECK(book.asks.front().price == 102);
        CHECK(book.asks.back().price == 103);
        CHECK(book.asks.back().qty == 6);

        deliver(pipeline, btc, "book", R"({"t":3,"u":7,"bids":[],"asks":[]})");
        deliver(pipeline,
                btc,
                "book.update",
                R"({"t":4,"pu":7,"u":9,"update":{"bids":[],"asks":[]}},)"
                R"({"t":5,"pu":9,"u":13,"update":{"bids":[],"asks":[["105","1","1"]]}})");
        CHECK(ctx.events == "SBBAAFUBBAFSFUFUAF");
        CHECK(ctx.feed_data().orig_ts == clock::from_ts(5000));
        CHECK(book.bids.empty());
        REQUIRE(book.asks.size() == 1);
        CHECK(book.asks.front().price == 105);
    }

    TEST_CASE("Crypto.com checks each instrument's predecessor before announcing an update")
    {
        relay<feed> pipeline{feed::config{}};
        const auto& ctx = pipeline.ctx();
        const auto update = R"({"t":3,"pu":9,"u":14,"update":{"bids":[["100","0","0"]],"asks":[]}})";
        CHECK_THROWS_AS(deliver(pipeline, btc, "book.update", update), std::runtime_error);
        CHECK(ctx.events.empty());

        deliver(pipeline, btc, "book", R"({"t":1,"u":7,"bids":[["100","3","1"]],"asks":[]})");
        deliver(pipeline, eth, "book", R"({"t":2,"u":9,"bids":[["100","2","1"]],"asks":[]})");
        CHECK_THROWS_AS(deliver(pipeline, btc, "book.update", update), std::runtime_error);
        CHECK(ctx.events == "SBFSBF");
        deliver(pipeline, eth, "book.update", update);
        CHECK(ctx.events == "SBFSBFUBF");
        CHECK(ctx.get_native_ob(eth).bids.empty());
        REQUIRE(ctx.get_native_ob(btc).bids.size() == 1);
        CHECK(ctx.get_native_ob(btc).bids.front().qty == 3);
    }
} // namespace
