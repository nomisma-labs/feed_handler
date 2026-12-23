// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/nlohmann_json.h>

export module nom.feed_handler:file_feeder;

import std;
import nom.core;
import nom.market;
import nom.md;
import :events;

namespace nom::detail
{
    // Each stream keeps one record buffered while the other symbols advance.
    struct file_feed_stream
    {
        file_feed_stream(const instrument& source, const std::filesystem::path& folder);

        inline bool read_next()
        {
            for (;;)
            {
                if (!input_)
                {
                    if (next_file_ == files_.size())
                        return false;
                    input_.emplace(files_[next_file_++]);
                    line_number_ = 0;
                }
                if (std::getline(input_->stream(), line_))
                    break;
                if (input_->stream().bad() || !input_->stream().eof())
                    throw std::runtime_error("Failed to read " + files_[next_file_ - 1].string());
                input_.reset();
            }

            ++line_number_;
            const char* begin = line_.data();
            const char* end = begin + line_.size();
            clock::timestamp timestamp{};
            const auto [separator, error] = std::from_chars(begin, end, timestamp);
            if (error != std::errc{} || separator == end || *separator != ' ')
                throw std::runtime_error(std::format(
                    "{}:{}: expected a timestamp followed by a space", files_[next_file_ - 1].string(), line_number_));
            const auto received_at = clock::from_ts(timestamp);
            if (received_at < record.recv_ts)
                throw std::runtime_error(std::format("{}:{}: out-of-order timestamp {} after {}",
                                                     files_[next_file_ - 1].string(),
                                                     line_number_,
                                                     timestamp,
                                                     clock::ts(record.recv_ts)));
            record = {received_at, std::string_view(separator + 1, end)};
            return true;
        }

        instrument_ptr source;
        event::market_data record{clock::time_point::min(), {}};

    private:
        std::vector<std::filesystem::path> files_;
        std::size_t next_file_{};
        std::optional<read_fstream> input_;
        std::size_t line_number_{};
        std::string line_;
    };

    template <typename Traits> void replay_files(auto* node, auto deliver)
    {
        auto& ctx = nom::ctx(node);
        const auto& config = ctx.cfg().file_feeder;
        if (const auto valid = config.validate(); !valid)
            throw std::invalid_argument("/file_feeder" + valid.error());
        if (config.max_events == 0u)
            return;

        using stream = file_feed_stream;
        const auto later = [](const stream* left, const stream* right)
        {
            if (left->record.recv_ts != right->record.recv_ts)
                return left->record.recv_ts > right->record.recv_ts;
            return left->source->id > right->source->id;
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
        relay<Traits>::pass_response(node, event::sim::feed_started{start_time});
        std::uint64_t replayed = 0;
        stream* input = nullptr;
        do
        {
            input = pending.top();
            pending.pop();
            deliver(input->source, std::as_const(input->record));
            if (config.max_events && ++replayed == *config.max_events)
                break;
            if (input->read_next())
                pending.push(input);
        } while (!pending.empty());
        relay<Traits>::pass_response(node, event::sim::feed_finished{input->record.recv_ts});
    }
} // namespace nom::detail

export namespace nom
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
                auto& node = static_cast<file_feeder&>(body);
                const auto deliver = [&](instrument_ptr source, const event::market_data& record)
                {
                    feed_instrument_ = source;
                    relay<Traits>::pass_response(&node, record);
                };
                detail::replay_files<Traits>(&node, deliver);
            }

            // Identifies the source of the market_data response during synchronous delivery.
            instrument_ptr feed_instrument() const noexcept
            {
                return feed_instrument_;
            }

        private:
            instrument_ptr feed_instrument_;
        };
    };
} // namespace nom
