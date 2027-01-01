// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 16
// GCC 16 crashes in nonnull_arg_p when optimizing the imported snprintf wrapper.
#include <cstdio>
#endif

#include <base/util/compiler_workarounds.h>
#include <base/util/enum.h>

export module nom.feed_handler:sim_feed_handler;

import std;
import nom.app;
import nom.core;
import nom.market;
import nom.md;

import :feeds_holder;
import :file_feed_stream;
import :ob_events;
import :order_book;
import :sim_exchange_feed_handler;
import :sim_feed_handler_config;
import :sim_pacer;
import :sim_traits;

namespace nom::sim::detail
{
    NOM_ENUM(sim_feed_handler_status, std::uint8_t, init, started, prepared_to_replay, running, finished)

    using nom::detail::file_feed_stream;

    struct later_replay_stream
    {
        bool operator()(const file_feed_stream* left, const file_feed_stream* right) const noexcept
        {
            if (left->record.recv_ts != right->record.recv_ts)
                return left->record.recv_ts > right->record.recv_ts;
            return left->instr_ptr->id > right->instr_ptr->id;
        }
    };
    using replay_stream_queue =
        std::priority_queue<file_feed_stream*, std::vector<file_feed_stream*>, later_replay_stream>;

    clock::time_point calculate_stop_time(clock::time_point first, std::string_view duration)
    {
        using namespace std::chrono_literals;
        const clock::duration unit = duration.back() == 'h' ? 1h : 1min;
        std::uint64_t count{};
        const auto result = std::from_chars(duration.data(), duration.data() + duration.size() - 1, count);

        // A cutoff beyond the last representable timestamp includes every record.
        const auto last = clock::time_point::max();
        const auto remaining = static_cast<std::uint64_t>(clock::ts(last)) - clock::ts(first);
        if (result.ec != std::errc{} || count > remaining / unit.count())
            return last;
        return clock::from_ts(clock::ts(first) + count * unit.count());
    }

    template <typename SimFeedHandler> class sim_feeder
    {
        using callback = std::function<void(instrument_ptr, const event::market_data&)>;

    public:
        explicit sim_feeder(SimFeedHandler* parent) : parent_(parent)
        {
        }

        void register_feed(exchange target, callback deliver)
        {
            const std::size_t index = std::to_underlying(target);
            if (index >= callbacks_.size())
                callbacks_.resize(index + 1);
            callbacks_[index] = std::move(deliver);
        }

        void prepare_replay()
        {
            const auto& config = parent_->cfg();
            for (const auto& [target, raw] : config)
            {
                if (!SimFeedHandler::supported_feeds::contains(target))
                    continue;

                for (const auto& [key, folder] : raw.template get<cfg_map<cfg_path>>())
                {
                    const auto& instr = parent_->get_instrument(symbol{key});
                    const auto exchange = instr.symbol.exchange;
                    if (exchange != target)
                        throw std::invalid_argument(
                            std::format("/sim_feed_handler/{}/{}: symbol belongs to a different exchange",
                                        enum_to_string(target),
                                        key));

                    const auto index = std::to_underlying(exchange);
                    if (index >= callbacks_.size() || !callbacks_[index])
                        throw std::invalid_argument(std::format("No simulated feed for {}", enum_to_string(exchange)));

                    auto& input = streams_.emplace_back(instr, folder.path);
                    if (input.read_next())
                        pending_.push(&input);
                }
            }

            if (pending_.empty())
                throw std::runtime_error("sim_feed_handler: all configured streams are empty");

            const auto first = pending_.top()->record.recv_ts;
            if (config.stop_after)
                stop_at_ = calculate_stop_time(first, *config.stop_after);

            // Only the simulation clock origin includes the allowance for feed latency.
            start_time_ = clock::hour_start(first - std::chrono::seconds{10});
        }

        void run()
        {
            SimFeedHandler::relay::pass_response(parent_, event::sim::feed_started{start_time_});
            if (const auto& speed = parent_->cfg().run_speed)
            {
                pacer_ = std::make_unique<replay_pacer>(pending_.top()->record.recv_ts, *speed);
                pacer_->timer.set_callback([this] { replay_events(*pacer_); });
                replay_events(*pacer_);
                pacer_->io.run();
                pacer_.reset();
            }
            else
                replay_events();

            SimFeedHandler::relay::pass_response(parent_, event::sim::feed_finished{last_recv_ts_});
            pending_ = {};
            streams_.clear();
        }

    private:
        void replay_events()
        {
            while (!pending_.empty() && pending_.top()->record.recv_ts <= stop_at_)
                deliver_next_event();
        }

        void replay_events(replay_pacer& pacer)
        {
            while (!pending_.empty() && pending_.top()->record.recv_ts <= stop_at_)
            {
                const auto delay = pacer.delay_until(pending_.top()->record.recv_ts);
                if (delay > clock::duration::zero())
                {
                    pacer.timer.arm_after(delay);
                    return;
                }
                deliver_next_event();
            }
        }

        void deliver_next_event()
        {
            auto& input = *pending_.top();
            pending_.pop();
            last_recv_ts_ = input.record.recv_ts;
            // The payload borrows the stream's line buffer until this call returns.
            callbacks_[std::to_underlying(input.instr_ptr->symbol.exchange)](input.instr_ptr, input.record);
            if (input.read_next())
                pending_.push(&input);
        }

        SimFeedHandler* parent_;
        std::vector<callback> callbacks_;
        std::deque<file_feed_stream> streams_;
        replay_stream_queue pending_;
        std::unique_ptr<replay_pacer> pacer_;
        clock::hour_point start_time_{};
        clock::time_point stop_at_ = clock::time_point::max();
        clock::time_point last_recv_ts_{};
    };
} // namespace nom::sim::detail

export namespace nom::sim
{
    template <typename Traits> struct feed_handler
    {
        using relay = nom::relay<Traits>;
        using supported_feeds = typename apply_custom_traits_t<Traits, feed_handler_traits>::supported_feeds;

        class context_mixin
        {
        public:
            instrument_ptr feed_instrument() const noexcept
            {
                return instr_;
            }

            clock::time_point feed_recv_ts() const noexcept
            {
                return recv_ts_;
            }

            const ob::order_book& get_native_ob(inst_id id) const noexcept
            {
                return books_[id.id];
            }

            const ob::order_book& curr_native_ob() const noexcept
            {
                return get_native_ob(instr_->id);
            }

            void run_feeder()
            {
                using enum detail::sim_feed_handler_status;
                switch (status_)
                {
                case prepared_to_replay:
                    status_ = running;
                    try
                    {
                        auto& body = static_cast<typename Traits::body&>(*this);
                        static_cast<feed_handler&>(body).feeder_.run();
                    }
                    catch (...)
                    {
                        status_ = finished;
                        throw;
                    }
                    status_ = finished;
                    return;
                case init:
                case started:
                case running:
                case finished:
                    return;
                }
            }

        private:
            friend feed_handler;
            std::vector<ob::order_book> books_ = ob::detail::make_order_books(nom::ctx<Traits>(this).instruments());
            instrument_ptr instr_;
            clock::time_point recv_ts_{};
            detail::sim_feed_handler_status status_ = detail::sim_feed_handler_status::init;
        };

        feed_handler() : feeds_(this, cfg()), feeder_(this)
        {
            bind_feeds(supported_feeds{});
        }

        feed_handler(const feed_handler&) = delete;
        feed_handler& operator=(const feed_handler&) = delete;

        // GCC 16 loses config_owner's initialization order when it inlines this lookup into the constructor.
        NOM_GCC16_NOINLINE const feed_handler_config& cfg() noexcept
        {
            return nom::ctx(this).cfg().sim_feed_handler;
        }

        const instrument& get_instrument(const symbol& key) const
        {
            return nom::ctx(this).get_instrument(key);
        }

        std::span<ob::order_book> shared_native_books() noexcept
        {
            return nom::ctx(this).books_;
        }

        void set_feed_context(instrument_ptr instr, clock::time_point recv_ts) noexcept
        {
            auto& ctx = nom::ctx(this);
            ctx.instr_ = instr;
            ctx.recv_ts_ = recv_ts;
        }

        template <typename Command> void on_request(const Command& command)
        {
            feeds_.request_all(command);
            if constexpr (std::same_as<Command, event::app_start>)
                on_start(command);
            else
                relay::pass_request(this, command);
        }

    private:
        void on_start(event::app_start command)
        {
            using enum detail::sim_feed_handler_status;
            auto& ctx = nom::ctx(this);
            switch (ctx.status_)
            {
            case init:
                ctx.status_ = started;
                try
                {
                    feeder_.prepare_replay();
                    relay::pass_request(this, command);
                }
                catch (...)
                {
                    ctx.status_ = finished;
                    throw;
                }
                ctx.status_ = prepared_to_replay;
                return;
            case started:
            case prepared_to_replay:
            case running:
            case finished:
                return relay::pass_request(this, command);
            }
        }

        template <exchange... Exchanges> void bind_feeds(sim::supported_feeds<Exchanges...>)
        {
            (bind_feed<Exchanges>(), ...);
        }

        template <exchange Exchange> void bind_feed()
        {
            if (auto* feed = feeds_.template get_feed<Exchange>())
            {
                feeder_.register_feed(Exchange,
                                      [feed](instrument_ptr instr, const event::market_data& record)
                                      {
                                          feed->ctx().set_feed_context(instr, record.recv_ts);
                                          feed->respond(record);
                                      });
            }
        }

        nom::detail::feeds_holder<Traits, supported_feeds> feeds_;
        detail::sim_feeder<feed_handler> feeder_;
    };
} // namespace nom::sim
