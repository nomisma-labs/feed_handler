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
    using namespace std::chrono_literals;

    template <typename Traits> struct observer
    {
        struct context_mixin
        {
            std::optional<clock::hour_point> start_time;
            std::vector<clock::time_point> records;
        };

        void on_response(const event::sim::feed_started& start)
        {
            auto& context = ctx(this);
            REQUIRE_FALSE(context.start_time);
            context.start_time = start.start_time;
        }

        void on_response(const event::market_data& record)
        {
            auto& context = ctx(this);
            REQUIRE(context.start_time);
            context.records.push_back(record.recv_ts);
        }
    };

    struct replay : assembly<replay, config_owner, instrument_store, observer, file_feeder>
    {
        struct config
        {
            cfg_vector<instrument> instruments{{{}, symbol{"okx_spot.BTC-USDT"}}, {{}, symbol{"okx_spot.ETH-USDT"}}};
            file_feeder_config file_feeder;

            std::expected<void, std::string> validate() const
            {
                return file_feeder.validate();
            }
        };

        struct custom_traits : event_suppressors
        {
            using suppressed_requests = type_list<event::app_start>;
        };
    };

    struct capture
    {
        std::filesystem::path folder =
            std::filesystem::temp_directory_path() / std::format("nom_feeder_{}", clock::ts());
        replay::config config;

        capture()
        {
            REQUIRE(std::filesystem::create_directory(folder));
            std::filesystem::create_directory(folder / "meta");
            std::ofstream(folder / "meta/index.json")
                << R"({"files":[{"symbol":"BTC-USDT","path":"btc.dat"},{"symbol":"ETH-USDT","path":"eth.dat"}]})";
            for (const auto& entry : config.instruments)
                config.file_feeder.feeds.emplace(entry.symbol, folder.string());
        }

        ~capture()
        {
            std::error_code error;
            std::filesystem::remove_all(folder, error);
        }
    };
} // namespace

TEST_CASE_METHOD(capture, "Replay starts once before the earliest record across all streams")
{
    const clock::time_point btc{12h + 30min}, eth{12h + 10s - 1us};
    std::ofstream(folder / "btc.dat") << clock::ts(btc) << " btc\n";
    std::ofstream(folder / "eth.dat") << clock::ts(eth) << " eth\n";
    relay<replay> app(config);
    app.request(event::app_start{});
    CHECK(app.ctx().start_time == clock::hour_point{11h});
    CHECK(app.ctx().records == std::vector{eth, btc});
}

TEST_CASE_METHOD(capture, "The start event does not count towards the replay limit")
{
    const clock::time_point first{12h + 10s};
    std::ofstream(folder / "btc.dat") << clock::ts(first) << " first\n" << clock::ts(first + 1s) << " second\n";
    std::ofstream{folder / "eth.dat"};
    config.file_feeder.max_events = cfg_uint{1};
    relay<replay> app(config);
    app.request(event::app_start{});
    CHECK(app.ctx().start_time == clock::hour_point{12h});
    CHECK(app.ctx().records == std::vector{first});
}

TEST_CASE_METHOD(capture, "Replay without market data emits no start event")
{
    SECTION("Empty streams")
    {
        std::ofstream{folder / "btc.dat"};
        std::ofstream{folder / "eth.dat"};
    }
    SECTION("Zero limit")
    {
        config.file_feeder.max_events = cfg_uint{0};
    }
    relay<replay> app(config);
    app.request(event::app_start{});
    CHECK_FALSE(app.ctx().start_time);
    CHECK(app.ctx().records.empty());
}
