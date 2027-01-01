// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/nlohmann_json.h>

export module nom.feed_handler:file_feeder;

import std;
import nom.core;
import nom.market;
import nom.md;
import :ob_events;
import :file_feed_stream;

export namespace nom::sim
{
    struct file_feeder_config
    {
        std::map<symbol, cfg_path> feeds;
        cfg_optional<cfg_uint> max_events;

        std::expected<void, std::string> validate() const;

        friend std::true_type nom_config_type(file_feeder_config*)
        {
            return {};
        }
        friend void to_json(nlohmann::json& document, const file_feeder_config& config);
        friend void from_json(const nlohmann::json& document, file_feeder_config& config);
    };

    template <typename Traits> struct file_feeder
    {
        class context_mixin
        {
        public:
            void run_feeder()
            {
                auto& body = static_cast<typename Traits::body&>(*this);
                static_cast<file_feeder&>(body).run();
            }

            // Identifies the instrument during synchronous market_data delivery.
            instrument_ptr feed_instrument() const noexcept
            {
                return instr_;
            }

            clock::time_point feed_recv_ts() const noexcept
            {
                return recv_ts_;
            }

        private:
            friend file_feeder;
            instrument_ptr instr_;
            clock::time_point recv_ts_{};
        };

    private:
        void run()
        {
            auto& ctx = nom::ctx(this);
            const auto& config = ctx.cfg().file_feeder;
            if (const auto valid = config.validate(); !valid)
                throw std::invalid_argument("/file_feeder" + valid.error());
            if (config.max_events == 0u)
                return;

            using stream = nom::detail::file_feed_stream;
            const auto later = [](const stream* left, const stream* right)
            {
                if (left->record.recv_ts != right->record.recv_ts)
                    return left->record.recv_ts > right->record.recv_ts;
                return left->instr_ptr->id > right->instr_ptr->id;
            };
            std::deque<stream> streams;
            std::priority_queue<stream*, std::vector<stream*>, decltype(later)> pending;
            for (const auto& [symbol, folder] : config.feeds)
            {
                auto& input = streams.emplace_back(ctx.get_instrument(symbol), folder.path);
                if (input.read_next())
                    pending.push(&input);
            }

            if (pending.empty())
                return;

            // Allow for feed latency before the parser exposes the first exchange timestamp.
            const auto start_time = clock::hour_start(pending.top()->record.recv_ts - std::chrono::seconds{10});
            relay<Traits>::pass_response(this, event::sim::feed_started{start_time});
            std::uint64_t replayed = 0;
            stream* input = nullptr;
            do
            {
                input = pending.top();
                pending.pop();
                ctx.instr_ = input->instr_ptr;
                ctx.recv_ts_ = input->record.recv_ts;
                relay<Traits>::pass_response(this, std::as_const(input->record));
                if (config.max_events && ++replayed == *config.max_events)
                    break;
                if (input->read_next())
                    pending.push(input);
            } while (!pending.empty());
            relay<Traits>::pass_response(this, event::sim::feed_finished{ctx.recv_ts_});
        }
    };
} // namespace nom::sim
