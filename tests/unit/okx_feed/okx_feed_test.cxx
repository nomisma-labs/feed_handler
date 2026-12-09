// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

import std;
import nom.app;
import nom.core;
import nom.feed_handler;
import nom.market;
import nom.md;

namespace
{
    using namespace nom;

    static_assert(std::is_empty_v<event::sim::ob_reset>);
    static_assert(std::same_as<decltype(event::sim::start_ob_update::received_at), clock::time_point>);
    static_assert(std::same_as<decltype(event::sim::start_ob_update::exchange_time), clock::time_point>);
    static_assert(std::is_empty_v<event::finish_ob_update>);
    static_assert(!ob::builder_traits::emit_sim_ob_update_events);

    constexpr inst_id btc{0};
    constexpr inst_id eth{1};
    constexpr auto received_at = clock::from_ts(7654321);

    struct logger_fixture
    {
        logger_fixture()
        {
            init_logger(main_logger);
        }
    };

    struct book_update
    {
        inst_id instrument;
        clock::time_point received_at, exchange_time;
    };

    template <typename Traits> struct observer
    {
        struct context_mixin
        {
            instrument_ptr active;
            std::vector<book_update> books;
            std::vector<std::pair<inst_id, event::ticker>> tickers;
            std::vector<std::pair<inst_id, event::trade>> trades;

            instrument_ptr current_instrument() const
            {
                return active;
            }
        };

        void on_response(const auto&)
        {
            FAIL("An exchange or raw market data event reached the platform observer");
        }
        void on_response(const event::ticker& event)
        {
            auto& context = ctx(this);
            context.tickers.emplace_back(context.current_instrument()->id, event);
        }
        void on_response(const event::trade& event)
        {
            if (last_trade_)
                CHECK(last_trade_ == &event);
            last_trade_ = &event;
            auto& context = ctx(this);
            context.trades.emplace_back(context.current_instrument()->id, event);
        }

        void on_response(const event::finish_ob_update&)
        {
            auto& context = ctx(this);
            const auto instrument = context.current_instrument();
            const auto& book = context.curr_native_ob();
            CHECK(&book == &context.get_native_ob(instrument->id));
            CHECK(&*book.instr_ptr == &context.get_instrument(instrument->symbol));
            const auto& sim = context.curr_sim_ob();
            CHECK(&sim == &context.get_sim_ob(instrument->id));
            CHECK(&sim != &book);
            CHECK(sim == book);
            CHECK(sim.ts == book.ts);
            context.books.push_back({instrument->id, book.ts, context.okx_feed_data().exchange_time});
        }

    private:
        const event::trade* last_trade_{};
    };

    template <typename Traits> struct level_observer
    {
        struct context_mixin
        {
            std::vector<inst_id> book_resets;
            std::vector<std::pair<side, ob::level>> level_updates;
        };

        void on_response(const event::sim::ob_reset& reset)
        {
            auto& context = ctx(this);
            REQUIRE_FALSE(updating_instrument_);
            context.book_resets.push_back(context.current_instrument()->id);
            CHECK(context.curr_native_ob().bids.empty());
            CHECK(context.curr_native_ob().asks.empty());
            relay<Traits>::pass_response(this, reset);
            CHECK(context.curr_sim_ob().bids.empty());
            CHECK(context.curr_sim_ob().asks.empty());
        }

        void on_response(const event::sim::start_ob_update& start)
        {
            auto& context = ctx(this);
            REQUIRE_FALSE(updating_instrument_);
            updating_instrument_ = context.current_instrument()->id;
            CHECK(start.received_at == context.okx_feed_data().received_at);
            CHECK(start.exchange_time == context.okx_feed_data().exchange_time);
            CHECK(context.curr_native_ob().ts == start.received_at);
            relay<Traits>::pass_response(this, start);
            CHECK(context.curr_sim_ob().ts == start.received_at);
        }

        template <side Side> void on_response(const event::sim::ob_level_update<Side>& update)
        {
            REQUIRE(updating_instrument_ == ctx(this).current_instrument()->id);
            ctx(this).level_updates.emplace_back(Side, update);
            relay<Traits>::pass_response(this, update);
        }

        void on_response(const event::finish_ob_update& finish)
        {
            REQUIRE(updating_instrument_ == ctx(this).current_instrument()->id);
            updating_instrument_.reset();
            relay<Traits>::pass_response(this, finish);
        }

    private:
        std::optional<inst_id> updating_instrument_;
    };

    template <typename Traits> struct wire_observer
    {
        struct context_mixin
        {
            std::vector<std::string> wire_events;
        };

        void on_response(const okx::event::start_snapshot& event)
        {
            observe(event, "start_snapshot");
        }

        void on_response(const okx::event::start_depth_update& event)
        {
            observe(event, "start_depth_update");
        }

        template <side SideV> void on_response(const okx::event::level<SideV>& event)
        {
            const auto& level = ctx(this).okx_feed_data().level;
            static_assert(std::same_as<decltype(level.price), std::string_view>);
            static_assert(std::same_as<decltype(level.qty), std::string_view>);
            observe(event, std::format("{} {} {}", SideV == side::buy ? "bid" : "ask", level.price, level.qty));
        }

        void on_response(const okx::event::finish_depth_update& event)
        {
            observe(event, "finish_depth_update");
        }

        void on_response(const okx::event::ticker& event)
        {
            const auto& ticker = ctx(this).okx_feed_data().ticker;
            observe(
                event,
                std::format("ticker {}/{} {}/{}", ticker.bid.price, ticker.bid.qty, ticker.ask.price, ticker.ask.qty));
        }

        void on_response(const okx::event::trade& event)
        {
            const auto& trade = ctx(this).okx_feed_data().trade;
            observe(event, std::format("trade {} {} {}", trade.trade_id, trade.price, trade.qty));
        }

    private:
        const okx::feed_data* storage_{};

        template <typename Event> void observe(const Event& event, std::string description)
        {
            static_assert(std::is_empty_v<Event>);
            auto& context = ctx(this);
            static_assert(std::same_as<decltype(context.okx_feed_data()), const okx::feed_data&>);
            const auto& data = context.okx_feed_data();
            if (storage_)
                CHECK(storage_ == &data);
            storage_ = &data;
            context.wire_events.push_back(std::move(description));
            relay<Traits>::pass_response(this, event);
        }
    };

    struct feed : assembly<feed,
                           config_owner,
                           instrument_store,
                           observer,
                           ob::sim_ob_validator,
                           ob::sim_ob_builder,
                           level_observer,
                           okx::ob_builder,
                           wire_observer,
                           okx::feed_parser>
    {
        struct custom_traits : ob::builder_traits
        {
            static constexpr bool emit_sim_ob_update_events = true;
        };

        struct config
        {
            cfg_vector<instrument> instruments{
                {{}, symbol{"okx_spot.BTC-USDT"}, {0.01}, {0.01}, {1}},
                {{}, symbol{"okx_spot.ETH-USDT"}, {0.01}, {0.01}, {1}},
            };

            std::expected<void, std::string> validate() const
            {
                return validate_instruments(instruments);
            }
        };
    };

    void deliver(relay<feed>& pipeline,
                 inst_id id,
                 std::string_view payload,
                 clock::time_point capture_time = received_at)
    {
        pipeline.ctx().active = instrument_ptr{pipeline.ctx().get_instrument(id)};
        pipeline.respond(event::market_data{capture_time, payload});
    }

    ob::level level(double price, int qty)
    {
        return {ob::price{price}, ob::qty{qty}};
    }

    void check_levels(const ob::order_book::side_list& actual, std::initializer_list<ob::level> expected)
    {
        CHECK(std::equal(actual.begin(),
                         actual.end(),
                         expected.begin(),
                         expected.end(),
                         [](const ob::level& lhs, const ob::level& rhs) { return lhs == rhs; }));
    }
} // namespace

TEST_CASE("Moving a populated book preserves its pooled levels")
{
    static_assert(!std::is_copy_constructible_v<ob::order_book>);
    const instrument source{btc, symbol{"okx_spot.BTC-USDT"}};
    const instrument target{eth, symbol{"okx_spot.ETH-USDT"}};
    ob::order_book first{source};
    auto* bid = first.construct(ob::price{100}, ob::qty{3});
    auto* ask = first.construct(ob::price{101}, ob::qty{2});
    first.bids.push_back(*bid);
    first.asks.push_back(*ask);

    std::vector<ob::order_book> books;
    books.emplace_back(std::move(first));
    first.bids.push_back(*first.construct(ob::price{90}, ob::qty{1}));
    check_levels(first.bids, {level(90, 1)});

    books.reserve(books.capacity() + 1);
    REQUIRE(books.front().bids.size() == 1);
    REQUIRE(books.front().asks.size() == 1);
    REQUIRE(&books.front().bids.front() == bid);
    REQUIRE(&books.front().asks.front() == ask);

    ob::order_book assigned{target};
    assigned.bids.push_back(*assigned.construct(ob::price{10}, ob::qty{1}));
    assigned = std::move(books.front());
    books.clear();
    CHECK(&*assigned.instr_ptr == &source);
    REQUIRE(assigned.bids.size() == 1);
    REQUIRE(assigned.asks.size() == 1);
    REQUIRE(&assigned.bids.front() == bid);
    CHECK(&assigned.asks.front() == ask);
    CHECK(assigned.bids.front() < assigned.asks.front());
    assigned.bids.pop_front();
    assigned.destroy(bid);
    check_levels(assigned.asks, {level(101, 2)});
}

TEST_CASE_METHOD(logger_fixture, "A depth message updates only the book for its instrument")
{
    relay<feed> pipeline{feed::config{}};
    const auto& results = pipeline.ctx();
    const auto& btc_book = results.get_native_ob(btc);
    const auto& eth_book = results.get_native_ob(eth);

    deliver(pipeline, btc, R"({
        "arg":{"channel":"books"}, "action":"snapshot",
        "data":[{"ts":"1234","seqId":90,"prevSeqId":-1,"checksum":0,
                 "bids":[["100.00000000000000000000","5.0","0","1"],["99","3","0","1"]],
                 "asks":[["102","4","0","1"],["103","2","0","1"]]}]})");
    check_levels(btc_book.bids, {level(100, 5), level(99, 3)});
    check_levels(btc_book.asks, {level(102, 4), level(103, 2)});
    CHECK(eth_book.bids.empty());
    REQUIRE_FALSE(btc_book.bids.empty());
    const auto* resting_bid = &btc_book.bids.front();
    CHECK(results.wire_events == std::vector<std::string>{"start_snapshot",
                                                          "bid 100.00000000000000000000 5.0",
                                                          "bid 99 3",
                                                          "ask 102 4",
                                                          "ask 103 2",
                                                          "finish_depth_update"});
    REQUIRE(results.books.size() == 1);
    CHECK(results.books.front().instrument == btc);
    CHECK(results.books.front().exchange_time == clock::from_ts(1'234'000));

    deliver(pipeline, eth, R"({
        "arg":{"channel":"books","instId":"ETH-USDT"},"action":"snapshot",
        "data":[{"ts":"1235","seqId":300,"prevSeqId":-1,"checksum":0,
                 "bids":[["9","7","0","1"]],"asks":[["12","4","0","1"]]}]})");
    pipeline.ctx().wire_events.clear();
    deliver(pipeline, btc, R"({
        "arg":{"channel":"books","instId":"BTC-USDT"},"action":"update",
        "data":[{"ts":"1236","seqId":91,"prevSeqId":90,"checksum":0,
                 "bids":[["99","0","0","0"],["101","2","0","1"],["100","8","0","1"]],
                 "asks":[["102.5","6","0","1"],["104","0","0","0"],["102","0","0","0"]]}]})");
    CHECK(results.wire_events == std::vector<std::string>{"start_depth_update",
                                                          "bid 99 0",
                                                          "bid 101 2",
                                                          "bid 100 8",
                                                          "ask 102.5 6",
                                                          "ask 104 0",
                                                          "ask 102 0",
                                                          "finish_depth_update"});
    REQUIRE(results.books.size() == 3);
    CHECK(results.books[1].instrument == eth);
    CHECK(results.books.back().instrument == btc);
    CHECK(results.books.back().exchange_time == clock::from_ts(1'236'000));
    CHECK(btc_book.ts == received_at);
    CHECK(eth_book.ts == received_at);
    REQUIRE(btc_book.bids.size() == 2);
    CHECK(&btc_book.bids.back() == resting_bid);
    check_levels(btc_book.bids, {level(101, 2), level(100, 8)});
    check_levels(btc_book.asks, {level(102.5, 6), level(103, 2)});
    check_levels(eth_book.bids, {level(9, 7)});
    check_levels(eth_book.asks, {level(12, 4)});

    pipeline.ctx().wire_events.clear();
    const auto batch_received_at = received_at + std::chrono::microseconds{1};
    deliver(pipeline,
            btc,
            R"({
        "arg":{"channel":"books","instId":"BTC-USDT"},"action":"update","data":[
        {"ts":"1237","seqId":92,"prevSeqId":91,"bids":[["101","0","0","0"]],"asks":[]},
        {"ts":"1238","seqId":93,"prevSeqId":92,"bids":[["100","0","0","0"]],
         "asks":[["103","3x","0","1"],["103"],["104","3","0","1"]]},
        {"ts":"1239","seqId":94,"prevSeqId":93,"bids":[],"asks":[["102.5","0","0","0"]]}]})",
            batch_received_at);
    CHECK(std::ranges::contains(results.wire_events, "ask 103 3x"));
    REQUIRE(results.books.size() == 6);
    CHECK(results.books[3].exchange_time == clock::from_ts(1'237'000));
    CHECK(results.books[4].exchange_time == clock::from_ts(1'238'000));
    CHECK(results.books[5].exchange_time == clock::from_ts(1'239'000));
    CHECK(results.books[3].received_at == batch_received_at);
    CHECK(results.books[4].received_at == batch_received_at);
    CHECK(results.books[5].received_at == batch_received_at);
    CHECK(eth_book.ts == received_at);
    CHECK(btc_book.bids.empty());
    check_levels(btc_book.asks, {level(103, 2), level(104, 3)});

    deliver(pipeline,
            btc,
            R"({
        "arg":{"channel":"books","instId":"BTC-USDT"},"action":"snapshot",
        "data":[{"ts":"1240","seqId":97,"prevSeqId":-1,"checksum":0,
                 "bids":[],"asks":[["150","1","0","1"]]}]})",
            batch_received_at + std::chrono::microseconds{1});
    REQUIRE(results.books.size() == 7);
    CHECK(results.books.back().instrument == btc);
    CHECK(results.books.back().exchange_time == clock::from_ts(1'240'000));
    CHECK(btc_book.bids.empty());
    check_levels(btc_book.asks, {level(150, 1)});
    check_levels(eth_book.bids, {level(9, 7)});
    CHECK(results.book_resets == std::vector<inst_id>{btc, eth, btc});
    check_levels(results.get_sim_ob(eth).asks, {level(12, 4)});
}

TEST_CASE_METHOD(logger_fixture, "A replacement snapshot resets both books before publishing its levels")
{
    relay<feed> pipeline{feed::config{}};
    auto& results = pipeline.ctx();
    const auto& sim = results.get_sim_ob(btc);
    deliver(pipeline, btc, R"({"arg":{"channel":"books"},"action":"snapshot","data":[{"ts":"1",
        "bids":[["110","1"],["109","2"],["108","3"],["106","6"],["104","4"],["103","1"],
                ["102","1"],["101","1"],["100","1"],["99","1"],["98","1"]],
        "asks":[["115","2"],["116","3"]]}]})");
    REQUIRE(sim.bids.size() == 11);
    REQUIRE(results.book_resets == std::vector<inst_id>{btc});

    // Send a simulated-only update through the public protocol to deliberately diverge the books.
    const auto& data = results.okx_feed_data();
    pipeline.respond(event::sim::start_ob_update{data.received_at, data.exchange_time});
    SECTION("The validator catches a different resting quantity below the ten printed levels")
    {
        pipeline.respond(event::sim::ob_level_update<side::buy>{level(98, 7)});
        REQUIRE_THROWS_WITH(pipeline.respond(event::finish_ob_update{}),
                            Catch::Matchers::ContainsSubstring("bid level 11 native=98:1 sim=98:7"));
    }
    SECTION("The validator catches a different price when quantities and counts agree")
    {
        pipeline.respond(event::sim::ob_level_update<side::buy>{level(98, 0)});
        pipeline.respond(event::sim::ob_level_update<side::buy>{level(97, 1)});
        REQUIRE_THROWS_WITH(pipeline.respond(event::finish_ob_update{}),
                            Catch::Matchers::ContainsSubstring("bid level 11 native=98:1 sim=97:1"));
    }
    SECTION("The validator catches an extra trailing level")
    {
        pipeline.respond(event::sim::ob_level_update<side::sell>{level(130, 7)});
        REQUIRE_THROWS_WITH(pipeline.respond(event::finish_ob_update{}),
                            Catch::Matchers::ContainsSubstring("ask level 3 native=<end> sim=130:7"));
    }
    CHECK(results.books.size() == 1);

    results.level_updates.clear();
    deliver(pipeline, btc, R"({"arg":{"channel":"books"},"action":"snapshot","data":[{"ts":"2",
        "bids":[["109","5"],["107","4"],["106","6"]],"asks":[]}]})");
    using updates = std::vector<std::pair<side, ob::level>>;
    CHECK(results.book_resets == std::vector<inst_id>{btc, btc});
    CHECK(results.level_updates ==
          updates{{side::buy, level(109, 5)}, {side::buy, level(107, 4)}, {side::buy, level(106, 6)}});
    check_levels(sim.bids, {level(109, 5), level(107, 4), level(106, 6)});
    CHECK(sim.asks.empty());

    // Snapshot levels can repeat a price or arrive out of order.
    deliver(pipeline, btc, R"({"arg":{"channel":"books"},"action":"snapshot","data":[{"ts":"3",
        "bids":[["105","9"],["109","4"],["105","2"],["107","0"]],
        "asks":[["120","2"],["118","1"],["120","0"]]}]})");
    check_levels(sim.bids, {level(109, 4), level(105, 2)});
    check_levels(sim.asks, {level(118, 1)});

    results.level_updates.clear();
    deliver(pipeline, btc, R"({"arg":{"channel":"books"},"action":"update","data":[{"ts":"4",
        "bids":[["100","0"],["105","7"],["109","0"]],"asks":[]}]})");
    CHECK(results.level_updates == updates{{side::buy, level(105, 7)}, {side::buy, level(109, 0)}});

    results.level_updates.clear();
    deliver(pipeline, btc, R"({"arg":{"channel":"books"},"action":"update","data":[{"ts":"5","bids":[],"asks":[]}]})");
    CHECK(results.book_resets.size() == 3);
    check_levels(sim.bids, {level(105, 7)});
    check_levels(sim.asks, {level(118, 1)});
    deliver(
        pipeline, btc, R"({"arg":{"channel":"books"},"action":"snapshot","data":[{"ts":"6","bids":[],"asks":[]}]})");
    CHECK(results.book_resets.size() == 4);
    CHECK(results.level_updates.empty());
    CHECK(sim.bids.empty());
    CHECK(sim.asks.empty());
    CHECK(sim.ts == received_at);
}

TEST_CASE_METHOD(logger_fixture, "OKX accepts signed prices and nonnegative quantities")
{
    relay<feed> pipeline{feed::config{}};
    const auto& results = pipeline.ctx();
    const auto& book = results.get_native_ob(btc);

    deliver(pipeline, btc, R"({"arg":{"channel":"books"},"action":"snapshot","data":[
        {"ts":"1","bids":[["-3","2"],["-2.5","4"]],"asks":[["1","3"],["-1.5","5"],["0","2"]]}]})");
    check_levels(book.bids, {level(-2.5, 4), level(-3, 2)});
    check_levels(book.asks, {level(-1.5, 5), level(0, 2), level(1, 3)});

    deliver(pipeline, btc, R"({"arg":{"channel":"books"},"action":"update","data":[
        {"ts":"2","bids":[["-2.5","0"],["-3","-1"],["-4","3"],["-5",""]],"asks":[["0.00","1"]]}]})");
    check_levels(book.bids, {level(-3, 2), level(-4, 3)});
    check_levels(book.asks, {level(-1.5, 5), level(0, 1), level(1, 3)});

    deliver(pipeline, btc, R"({"arg":{"channel":"books"},"action":"update","data":[
        {"ts":"3","bids":[],"asks":[["0","0"]]}]})");
    check_levels(book.asks, {level(-1.5, 5), level(1, 3)});

    deliver(pipeline, btc, R"({"arg":{"channel":"tickers"},"data":[
        {"ts":"3","bidPx":"-2.5","bidSz":"0","askPx":"-1.5","askSz":"3"},
        {"ts":"4","bidPx":"-2.5","bidSz":"-1","askPx":"-1.5","askSz":"3"}]})");
    REQUIRE(results.tickers.size() == 1);
    const auto& ticker = results.tickers.front().second;
    CHECK(ticker.bid == level(-2.5, 0));
    CHECK(ticker.ask == level(-1.5, 3));

    deliver(pipeline, btc, R"({"arg":{"channel":"trades"},"data":[
        {"ts":"5","tradeId":"1","side":"sell","px":"-1.25","sz":"2"},
        {"ts":"6","tradeId":"2","side":"buy","px":"-1.25","sz":"-2"},
        {"ts":"7","tradeId":"3","side":"buy","px":"","sz":"2"},
        {"ts":"8","tradeId":"4","side":"buy","px":"-inf","sz":"2"}]})");
    REQUIRE(results.trades.size() == 1);
    const auto& trade = results.trades.front().second;
    CHECK(trade.price == ob::price{-1.25});
    CHECK(trade.qty == ob::qty{2});
}

TEST_CASE_METHOD(logger_fixture, "OKX exchange timestamps fit the platform clock")
{
    relay<feed> pipeline{feed::config{}};
    const auto& results = pipeline.ctx();
    constexpr auto last_ms = clock::unix_milliseconds(clock::time_point::max());
    for (const auto ms : {last_ms, last_ms + 1})
    {
        const auto payload = R"({"arg":{"channel":"books","instId":"BTC-USDT"},"action":"snapshot","data":[{"ts":")" +
                             std::to_string(ms) + R"(","bids":[],"asks":[]}]})";
        deliver(pipeline, btc, payload);
    }
    REQUIRE(results.books.size() == 1);
    CHECK(clock::unix_milliseconds(results.books.front().exchange_time) == last_ms);
    const auto eth_received_at = received_at + std::chrono::microseconds{1};
    deliver(pipeline,
            eth,
            R"({"arg":{"channel":"books","instId":"ETH-USDT"},"action":"update",
                               "data":[{"ts":"100","bids":[],"asks":[]}]})",
            eth_received_at);
    CHECK(
        results.wire_events ==
        std::vector<std::string>{"start_snapshot", "finish_depth_update", "start_depth_update", "finish_depth_update"});
    REQUIRE(results.books.size() == 2);
    CHECK(results.books.back().instrument == eth);
    CHECK(results.books.back().exchange_time == clock::from_ts(100'000));
    CHECK(results.get_sim_ob(btc).ts == received_at);
    CHECK(results.get_sim_ob(eth).ts == eth_received_at);
}

TEST_CASE_METHOD(logger_fixture, "Tickers and batched trades reach consumers without repricing the book")
{
    relay<feed> pipeline{feed::config{}};
    const auto& results = pipeline.ctx();
    const auto book_received_at = received_at - std::chrono::microseconds{1};
    deliver(pipeline,
            eth,
            R"({
        "arg":{"channel":"books","instId":"ETH-USDT"},"action":"snapshot",
        "data":[{"ts":"1000","seqId":5,"prevSeqId":-1,"checksum":0,
                 "bids":[["10","7","0","1"]],"asks":[["12","4","0","1"]]}]})",
            book_received_at);
    pipeline.ctx().wire_events.clear();
    deliver(pipeline, eth, R"({
        "arg":{"channel":"tickers","instId":"ETH-USDT"},"data":[{"instId":"ETH-USDT",
        "ts":"1010","last":"13.00","lastSz":"3","bidPx":"11","bidSz":"9.0","askPx":"14","askSz":"2"}]})");

    // Both trades belong to the ETH stream, including the row labelled BTC.
    std::string message = R"({"arg":{"channel":"trades","instId":"BTC-USDT"},"data":[
        {"instId":"BTC-USDT","tradeId":"457","px":"14","sz":"2","side":"buy","ts":"1011","count":"1"},
        {"instId":"ETH-USDT","tradeId":"458","px":"10.2500","sz":"7.50","side":"sell","ts":"1012","count":"1"}]})";
    const auto length = message.size();
    message += "bytes outside the payload";
    deliver(pipeline, eth, std::string_view{message}.substr(0, length));
    message.assign(message.size(), 'x');

    deliver(pipeline, eth, R"({"event":"subscribe","arg":{"channel":"books","instId":"ETH-USDT"}})");
    deliver(pipeline, eth, "{");
    deliver(pipeline, eth, R"({"arg":{"channel":"orders","instType":"ANY"},"data":[{"ordId":"1"}]})");
    const auto next_receive_time = received_at + std::chrono::milliseconds{1};
    deliver(pipeline,
            btc,
            R"({"arg":{"channel":"tickers","instId":"BTC-USDT"},"data":[{"instId":"BTC-USDT",
        "ts":"1014","bidPx":"16","bidSz":"6","askPx":"17","askSz":"1"}]})",
            next_receive_time);
    CHECK(
        results.wire_events ==
        std::vector<std::string>{"ticker 11/9.0 14/2", "trade 457 14 2", "trade 458 10.2500 7.50", "ticker 16/6 17/1"});
    REQUIRE(results.tickers.size() == 2);
    const auto& [ticker_instrument, ticker] = results.tickers.front();
    CHECK(ticker_instrument == eth);
    CHECK(ticker.received_at == received_at);
    CHECK(ticker.exchange_time == clock::from_ts(1'010'000));
    CHECK(ticker.bid == level(11, 9));
    CHECK(ticker.ask == level(14, 2));
    const auto& [second_instrument, second_ticker] = results.tickers.back();
    CHECK(second_instrument == btc);
    CHECK(second_ticker.received_at == next_receive_time);
    CHECK(second_ticker.bid == level(16, 6));
    CHECK(second_ticker.ask == level(17, 1));
    REQUIRE(results.trades.size() == 2);
    const auto& [first_instrument, first_trade] = results.trades.front();
    CHECK(first_instrument == eth);
    CHECK(first_trade.received_at == received_at);
    CHECK(first_trade.exchange_time == clock::from_ts(1'011'000));
    CHECK(first_trade.trade_id == "457");
    CHECK(first_trade.side == side::buy);
    const auto& [trade_instrument, trade] = results.trades.back();
    CHECK(trade_instrument == eth);
    CHECK(trade.trade_id == "458");
    CHECK(trade.received_at == received_at);
    CHECK(trade.exchange_time == clock::from_ts(1'012'000));
    CHECK(trade.side == side::sell);
    CHECK(trade.price == ob::price{1025, -2});
    CHECK(trade.qty == ob::qty{75, -1});
    CHECK(results.books.size() == 1);
    CHECK(results.get_native_ob(eth).ts == book_received_at);
    check_levels(results.get_native_ob(eth).bids, {level(10, 7)});
    check_levels(results.get_native_ob(eth).asks, {level(12, 4)});
}
