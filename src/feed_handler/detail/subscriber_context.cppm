// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

export module nom.feed_handler:subscriber_context;

import std;
import nom.core;
import nom.market;

namespace nom::detail
{
    // Only the subscriber that owns this context can change the current record.
    template <typename Subscriber> class subscriber_context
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

    private:
        friend Subscriber;
        instrument_ptr instr_;
        clock::time_point recv_ts_{};
    };

    // Read only plain strings and flat objects used for routing. The feed parser handles the payload.
    inline std::string_view extract_json_field(std::string_view text,
                                               std::string_view quoted_key,
                                               char open = '"',
                                               char close = '"') noexcept
    {
        const auto pos = text.find(quoted_key);
        if (pos == text.npos)
            return {};
        const auto colon = text.find_first_not_of(" \t\r\n", pos + quoted_key.size());
        if (colon == text.npos || text[colon] != ':')
            return {};
        const auto begin = text.find_first_not_of(" \t\r\n", colon + 1);
        if (begin == text.npos || text[begin] != open)
            return {};
        const auto end = text.find(close, begin + 1);
        if (end == text.npos)
            return {};
        return text.substr(begin + 1, end - begin - 1);
    }
} // namespace nom::detail
