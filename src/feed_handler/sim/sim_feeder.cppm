// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ == 16
// GCC 16 crashes in nonnull_arg_p when optimizing the imported snprintf wrapper.
#include <cstdio>
#endif

export module nom.feed_handler:sim_feeder;

import std;
import nom.core;
import nom.market;
import nom.md;
import :file_feeder;

export namespace nom
{
    template <typename Traits> struct sim_feeder
    {
        class context_mixin
        {
            using callback = std::function<void(instrument_ptr, const event::market_data&)>;

        public:
            void register_feed(exchange target, callback deliver)
            {
                if (!deliver)
                    throw std::invalid_argument("A simulated feed needs a callback");
                const std::size_t index = std::to_underlying(target);
                if (index >= routes_.size())
                    routes_.resize(index + 1);
                if (routes_[index])
                    throw std::logic_error(std::format("Duplicate simulated feed for {}", enum_to_string(target)));
                routes_[index] = std::move(deliver);
            }

            void unregister_feed(exchange target) noexcept
            {
                const auto index = std::to_underlying(target);
                if (index < routes_.size())
                    routes_[index] = nullptr;
            }

            void run_feeder()
            {
                auto& body = static_cast<typename Traits::body&>(*this);
                auto& node = static_cast<sim_feeder&>(body);
                const auto deliver = [this](instrument_ptr source, const event::market_data& record)
                {
                    const auto target = source->symbol.exchange;
                    const auto index = std::to_underlying(target);
                    if (index >= routes_.size() || !routes_[index])
                        throw std::invalid_argument(std::format("No simulated feed for {}", enum_to_string(target)));

                    // The payload borrows the file feeder's line buffer until this call returns.
                    routes_[index](source, record);
                };
                detail::replay_files<Traits>(&node, deliver);
            }

        private:
            std::vector<callback> routes_;
        };
    };
} // namespace nom
