// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <json_config/config.h>

import std;
import nom.json_config;
import nom.market;

namespace instrument_db
{
    struct app_config
    {
        nom::cfg_vector<nom::instrument> instruments;

        std::expected<void, std::string> validate() const
        {
            for (std::size_t i = 0; i < instruments.size(); ++i)
            {
                if (const auto result = instruments[i].validate(); !result)
                    return std::unexpected("/instruments/" + std::to_string(i) + result.error());
            }
            return {};
        }
    };

    NOM_JCONFIG(app_config, instruments)
} // namespace instrument_db

int main(int argc, char** argv)
{
    try
    {
        const auto arguments = nom::jcfg::parse_config_arguments(argc, argv, NOM_CONFIG_KEY_VALUE);
        if (arguments.help)
        {
            std::cout << "Usage: instrument_db [options]\n";
            nom::jcfg::print_config_help(std::cout);
            return 0;
        }
        if (!arguments.remaining_arguments.empty())
            throw std::invalid_argument("Unknown argument: " + arguments.remaining_arguments.front());

        if (arguments.options.check_config)
        {
            nom::jcfg::print_config_check<instrument_db::app_config>(std::cout, arguments.options);
            return 0;
        }

        const auto load_config = [&]
        {
            auto loaded = nom::jcfg::load_config<instrument_db::app_config>(arguments.options);
            return std::move(loaded.value);
        };
        const auto config = load_config();
        for (const auto& instrument : config.instruments)
            std::cout << instrument << '\n';
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
