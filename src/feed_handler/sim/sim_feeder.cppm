// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 16
// GCC 16 crashes in nonnull_arg_p when optimizing the imported snprintf wrapper.
#include <cstdio>
#endif

#include <json_config/nlohmann_json.h>
#include <spd_logger/logging.h>

export module nom.feed_handler:sim_feeder;

import std;
import nom.app;
import nom.core;
import nom.market;
import nom.md;
import :events;
import :file_feed_stream;

namespace nom::detail
{
    clock::time_point stop_time(clock::time_point first, std::string_view duration)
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

    struct later_stream
    {
        bool operator()(const file_feed_stream* left, const file_feed_stream* right) const noexcept
        {
            if (left->record.recv_ts != right->record.recv_ts)
                return left->record.recv_ts > right->record.recv_ts;
            return left->instr_ptr->id > right->instr_ptr->id;
        }
    };

    using stream_queue = std::priority_queue<file_feed_stream*, std::vector<file_feed_stream*>, later_stream>;
} // namespace nom::detail

export namespace nom
{
    struct sim_feeder_config
    {
        // Qualified symbols map directly to capture folders.
        std::map<symbol, cfg_path> feeds;
        // Whole minutes or hours from the first receive timestamp, e.g. "15m" or "2h".
        cfg_optional<cfg_string> stop_after;

        std::expected<void, std::string> validate() const
        {
            if (feeds.empty())
                return std::unexpected(": at least one symbol is required");
            for (const auto& [symbol, folder] : feeds)
                if (folder.path.empty())
                    return std::unexpected("/" + nlohmann::json(symbol).get<std::string>() + ": empty feed folder");
            return validate_stop_after();
        }

        friend std::true_type nom_config_type(sim_feeder_config*)
        {
            return {};
        }

        friend void to_json(nlohmann::json& document, const sim_feeder_config& config)
        {
            document = nlohmann::json::object();
            if (config.stop_after)
                document["stop_after"] = *config.stop_after;
            for (const auto& [symbol, folder] : config.feeds)
                document[nlohmann::json(symbol).get<std::string>()] = folder;
        }

        friend void from_json(const nlohmann::json& document, sim_feeder_config& config)
        {
            sim_feeder_config parsed;
            for (const auto& [name, value] : document.get_ref<const nlohmann::json::object_t&>())
            {
                if (name != "stop_after")
                    parsed.feeds.emplace(symbol(name), value.get<cfg_path>());
                else if (!value.is_null())
                    parsed.stop_after = value.get<cfg_string>();
            }
            // Reject invalid strings during mapping so --set can retry null as a JSON value.
            if (const auto valid = parsed.validate_stop_after(); !valid)
                throw std::invalid_argument("/sim_feeder" + valid.error());
            config = std::move(parsed);
        }

    private:
        std::expected<void, std::string> validate_stop_after() const
        {
            if (!stop_after)
                return {};
            const auto& text = *stop_after;
            if (text.size() < 2 || text.front() == '0' || (text.back() != 'm' && text.back() != 'h') ||
                text.find_first_not_of("0123456789") != text.size() - 1)
                return std::unexpected("/stop_after: expected positive whole minutes or hours, e.g. 5m or 1h");
            return {};
        }
    };

    template <typename Traits> struct sim_feeder
    {
        class context_mixin
        {
            using callback = std::function<void(instrument_ptr, const event::market_data&)>;

        public:
            void register_feed(exchange target, callback deliver)
            {
                if (is_started_)
                    LFATAL("Cannot register simulated feed for {} after app_start", enum_to_string(target));
                if (!deliver)
                    throw std::invalid_argument("A simulated feed needs a callback");
                const std::size_t index = std::to_underlying(target);
                if (index >= routes_.size())
                    routes_.resize(index + 1);
                if (routes_[index])
                    throw std::logic_error(std::format("Duplicate simulated feed for {}", enum_to_string(target)));
                routes_[index] = std::move(deliver);
            }

            void run_feeder()
            {
                auto& body = static_cast<typename Traits::body&>(*this);
                static_cast<sim_feeder&>(body).run();
            }

        private:
            friend sim_feeder;
            std::vector<callback> routes_;
            bool is_started_{};
        };

        void on_request(event::app_start command)
        {
            auto& ctx = nom::ctx(this);
            if (ctx.is_started_)
                return relay<Traits>::pass_request(this, command);

            ctx.is_started_ = true;
            auto pending = prepare_replay();
            relay<Traits>::pass_request(this, command);
            // Downstream startup handlers must finish before replay can deliver records.
            pending_ = std::move(pending);
        }

    private:
        detail::stream_queue prepare_replay()
        {
            auto& ctx = nom::ctx(this);
            const auto& config = ctx.cfg().sim_feeder;
            detail::stream_queue pending;
            for (const auto& [symbol, folder] : config.feeds)
            {
                const auto index = std::to_underlying(symbol.exchange);
                if (index >= ctx.routes_.size() || !ctx.routes_[index])
                    throw std::invalid_argument(
                        std::format("No simulated feed for {}", enum_to_string(symbol.exchange)));

                auto& input = streams_.emplace_back(ctx.get_instrument(symbol), folder.path);
                if (input.read_next())
                    pending.push(&input);
            }

            if (pending.empty())
                throw std::runtime_error("sim_feeder: all configured streams are empty");

            const auto first = pending.top()->record.recv_ts;
            if (config.stop_after)
                stop_at_ = detail::stop_time(first, *config.stop_after);

            // Only the simulation clock origin includes the allowance for feed latency.
            start_time_ = clock::hour_start(first - std::chrono::seconds{10});
            return pending;
        }

        void run()
        {
            if (pending_.empty())
                return;

            auto pending = std::exchange(pending_, {});
            relay<Traits>::pass_response(this, event::sim::feed_started{start_time_});

            const auto& routes = nom::ctx(this).routes_;
            clock::time_point last_recv_ts;
            do
            {
                auto& input = *pending.top();
                pending.pop();
                last_recv_ts = input.record.recv_ts;
                const auto& deliver = routes[std::to_underlying(input.instr_ptr->symbol.exchange)];
                // The payload borrows the stream's line buffer until this call returns.
                deliver(input.instr_ptr, input.record);
                if (input.read_next())
                    pending.push(&input);
            } while (!pending.empty() && pending.top()->record.recv_ts <= stop_at_);

            relay<Traits>::pass_response(this, event::sim::feed_finished{last_recv_ts});
            streams_.clear();
        }

        std::deque<detail::file_feed_stream> streams_;
        detail::stream_queue pending_;
        clock::hour_point start_time_{};
        clock::time_point stop_at_ = clock::time_point::max();
    };
} // namespace nom
