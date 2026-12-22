// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <catch2/catch_test_macros.hpp>
#include <json_config/config.h>

import std;
import nom.app;
import nom.core;
import nom.feed_handler;
import nom.market;
import nom.md;

namespace
{
    using namespace nom;

    template <typename Traits> struct observer
    {
        struct context_mixin
        {
            instrument_ptr feed_instrument() const noexcept
            {
                return instrument_ptr{nom::ctx<Traits>(this).get_instrument(inst_id{0})};
            }

            std::string events;
            std::vector<clock::time_point> exchange_times;
        };

        void on_response(const event::sim::start_ob_snapshot&)
        {
            const auto& book = ctx(this).curr_native_ob();
            CHECK(book.bids.empty());
            CHECK(book.asks.empty());
            ctx(this).events += 'S';
        }

        void on_response(const event::sim::start_ob_update&)
        {
            ctx(this).events += 'U';
        }

        template <side Side> void on_response(const event::sim::ob_level_update<Side>&)
        {
            ctx(this).events += Side == side::buy ? 'B' : 'A';
        }

        void on_response(const event::finish_ob_update&)
        {
            ctx(this).events += 'F';
        }

        void on_response(const event::trade&)
        {
            const auto& data = ctx(this).feed_data();
            CHECK(data.recv_ts == clock::from_ts(123456));
            ctx(this).exchange_times.push_back(data.orig_ts);
        }

        void on_response(const event::ticker&)
        {
            FAIL("Unexpected ticker");
        }
    };

    struct feed : assembly<feed, config_owner, instrument_store, observer, deribit::ob_builder, deribit::feed_parser>
    {
        struct custom_traits : ob::builder_traits
        {
            static constexpr bool emit_sim_ob_update_events = true;
        };

        struct config
        {
            cfg_vector<instrument> instruments{{{}, symbol{"deribit_spot.BTC_USDT"}, {1}, {0.0001}, {0.0001}}};

            std::expected<void, std::string> validate() const
            {
                return validate_instruments(instruments);
            }
        };
    };

    void deliver(relay<feed>& pipeline, std::string_view channel, std::string_view data)
    {
        const auto message = std::format(
            R"({{"jsonrpc":"2.0","method":"subscription","params":{{"channel":"{}.BTC_USDT.100ms","data":{}}}}})",
            channel,
            data);
        pipeline.respond(event::market_data{clock::from_ts(123456), message});
    }

    TEST_CASE("Deribit maps an empty section to its own endpoint and channels")
    {
        const jcfg::raw_config raw;
        auto config = raw.get<deribit::feed_config>();
        CHECK(*config.connection->endpoint == "wss://www.deribit.com/ws/api/v2");
        CHECK(*config.channels == std::vector<std::string>{"book", "ticker", "trades"});
        REQUIRE(config.validate());

        config.channels->push_back("ticker");
        CHECK_FALSE(config.validate());
        config.channels->clear();
        CHECK_FALSE(config.validate());
    }

    TEST_CASE("Deribit checks the previous change before opening a book row")
    {
        relay<feed> pipeline{feed::config{}};
        const auto& ctx = pipeline.ctx();
        deliver(
            pipeline,
            "book",
            R"({"type":"snapshot","change_id":7,"timestamp":123,"bids":[["new",4.8e4,0.002]],"asks":[["new",48001,1]]})");
        CHECK(ctx.events == "SBAF");
        const auto gap = R"({"type":"change","change_id":10,"prev_change_id":9,"timestamp":128,"bids":[],"asks":[]})";
        CHECK_THROWS_AS(deliver(pipeline, "book", gap), std::runtime_error);
        CHECK(ctx.events == "SBAF");
        deliver(
            pipeline,
            "book",
            R"({"type":"change","change_id":9,"prev_change_id":7,"timestamp":126,"bids":[],"asks":[["delete",48001,0]]})");
        deliver(pipeline, "book", gap);
        CHECK(ctx.events == "SBAFUAFUF");
        REQUIRE(ctx.curr_native_ob().bids.size() == 1);
        CHECK(ctx.curr_native_ob().bids.front().price == 48000);
        CHECK(ctx.curr_native_ob().asks.empty());
    }

    TEST_CASE("Deribit preserves the exchange time of each trade in a batch")
    {
        relay<feed> pipeline{feed::config{}};
        deliver(pipeline,
                "trades",
                R"([{"timestamp":121,"trade_id":"A","direction":"buy","price":48001,"amount":0.01},)"
                R"({"timestamp":122,"trade_id":"B","direction":"sell","price":48000,"amount":0.02}])");
        const std::vector expected{clock::from_ts(121000), clock::from_ts(122000)};
        CHECK(pipeline.ctx().exchange_times == expected);
    }
} // namespace
