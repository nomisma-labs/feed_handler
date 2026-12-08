// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

module;

#include <fmt/ostream.h>
#include <json_config/nlohmann_json.h>

export module nom.market:symbol;

import std;
import :exchange;

export namespace nom
{
    struct symbol
    {
        exchange venue{exchange::invalid};
        std::string name;

        symbol() : name("INVALID")
        {
        }

        symbol(exchange market, std::string instrument_name) : venue(market), name(std::move(instrument_name))
        {
            require_name();
        }

        explicit symbol(std::string_view qualified_name)
        {
            const auto dot_pos = qualified_name.find('.');
            if (dot_pos == std::string_view::npos)
                throw std::invalid_argument("Wrong symbol format: " + std::string(qualified_name) +
                                            "; expected <exchange.symbol> pair");

            venue = to_exchange(qualified_name.substr(0, dot_pos));
            if (venue == exchange::invalid)
                throw std::invalid_argument("Wrong symbol format: " + std::string(qualified_name) +
                                            "; unknown exchange: " + std::string(qualified_name.substr(0, dot_pos)));
            name = qualified_name.substr(dot_pos + 1);
            require_name();
        }

        auto operator<=>(const symbol&) const noexcept = default;

        friend std::true_type nom_config_type(symbol*)
        {
            return {};
        }

        friend std::ostream& operator<<(std::ostream& os, const symbol& sym)
        {
            return os << sym.venue << '.' << sym.name;
        }

        friend void to_json(nlohmann::json& j, const symbol& sym)
        {
            sym.require_name();
            const auto venue_name = enum_to_string(sym.venue);
            if (to_exchange(venue_name) == exchange::invalid)
                throw std::invalid_argument("Cannot serialize symbol with unknown exchange: " +
                                            std::string(venue_name));

            std::string value(venue_name);
            value += '.';
            value += sym.name;
            j = std::move(value);
        }

        friend void from_json(const nlohmann::json& j, symbol& sym)
        {
            sym = symbol(j.get_ref<const std::string&>());
        }

    private:
        void require_name() const
        {
            if (name.empty())
                throw std::invalid_argument("Empty symbol name for exchange " + std::string(enum_to_string(venue)));
        }
    };

} // namespace nom

template <> struct fmt::formatter<nom::symbol> : fmt::ostream_formatter
{
};
