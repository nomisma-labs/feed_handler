// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <json_config/nlohmann_json.h>

export module nom.feed_handler:raw_config;

import std;

export namespace nom
{
    // Preserve a JSON section until its owner selects the concrete configuration type.
    struct raw_config
    {
        nlohmann::json config = nlohmann::json::object();

        template <typename ConcreteConfig> ConcreteConfig get() const
        {
            return config.get<ConcreteConfig>();
        }

        friend std::true_type nom_config_type(raw_config*)
        {
            return {};
        }

        friend void to_json(nlohmann::json& document, const raw_config& value)
        {
            document = value.config;
        }

        friend void from_json(const nlohmann::json& document, raw_config& value)
        {
            value.config = document;
        }
    };
} // namespace nom
