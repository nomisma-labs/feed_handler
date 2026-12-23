// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 16
// GCC 16 crashes in nonnull_arg_p when optimizing the imported snprintf wrapper.
#include <cstdio>
#endif

export module nom.feed_handler:file_feed_stream;

import std;
import nom.core;
import nom.market;
import nom.md;

export namespace nom::detail
{
    // Each stream keeps one record buffered while the other symbols advance.
    struct file_feed_stream
    {
        file_feed_stream(const instrument& instr, const std::filesystem::path& folder);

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

        instrument_ptr instr_ptr;
        event::market_data record{clock::time_point::min(), {}};

    private:
        std::vector<std::filesystem::path> files_;
        std::size_t next_file_{};
        std::optional<read_fstream> input_;
        std::size_t line_number_{};
        std::string line_;
    };
} // namespace nom::detail
