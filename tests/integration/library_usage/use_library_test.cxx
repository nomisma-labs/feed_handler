// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <fmt/format.h>
#include <json_config/config.h>

import std;
import nom.app;
import nom.assembly;
import nom.core;
import nom.feed_handler;
import nom.json_config;
import nom.market;
import nom.md;

namespace consumer
{
    struct market_config
    {
        nom::exchange venue{};
        nom::instrument instrument;

        std::expected<void, std::string> validate() const
        {
            if (instrument.symbol.exchange != venue)
                return std::unexpected("Instrument and venue must match");
            return {};
        }
    };
    NOM_JCONFIG(market_config, venue, instrument)

    template <typename Traits> struct single_instrument
    {
        struct context_mixin
        {
            std::optional<nom::inst_id> updated_instrument;

            nom::instrument_ptr current_instrument() const
            {
                return nom::instrument_ptr{nom::ctx<Traits>(this).get_instrument(nom::inst_id{0})};
            }
        };
        void on_response(const nom::event::finish_ob_update&)
        {
            auto& context = nom::ctx(this);
            context.updated_instrument = context.current_instrument()->id;
        }

        void on_response(const nom::event::ticker&) const
        {
        }

        void on_response(const nom::event::trade&) const
        {
        }
    };

    struct store_assembly : nom::assembly<store_assembly,
                                          nom::config_owner,
                                          nom::instrument_store,
                                          single_instrument,
                                          nom::okx::ob_builder,
                                          nom::okx::feed_parser>
    {
        struct config
        {
            nom::cfg_vector<nom::instrument> instruments;

            std::expected<void, std::string> validate() const
            {
                return nom::validate_instruments(instruments);
            }
        };
    };

    template <typename Traits> struct test_clock
    {
        struct context_mixin
        {
            nom::clock::time_point now{};

            nom::clock::time_point current_time() const noexcept
            {
                return now;
            }
        };
    };

    struct sim_assembly : nom::assembly<sim_assembly,
                                        nom::config_owner,
                                        nom::instrument_store,
                                        single_instrument,
                                        test_clock,
                                        nom::ob::sim_ob_builder>
    {
        using config = store_assembly::config;
    };
} // namespace consumer

static_assert(nom::to_exchange("okx_perp") == nom::exchange::okx_perp);
static_assert(!nom::instrument_ptr{}->is_valid());

int main(int argc, char** argv)
{
    const auto arguments = nom::jcfg::parse_config_arguments(argc, argv);
    auto loaded = nom::jcfg::load_config<consumer::market_config>(arguments.options);
    const consumer::store_assembly::config config{{loaded.value.instrument}};
    nom::relay<consumer::store_assembly> store(config);
    const auto& stored = store.ctx().get_instrument(loaded.value.instrument.symbol);
    if (stored.id != nom::inst_id{0} || &stored != &store.ctx().get_instrument(stored.id))
        return 1;
    store.respond(
        nom::event::market_data{{}, R"({"arg":{"channel":"books","instId":"BTC-USDT-SWAP"},"action":"snapshot",
        "data":[{"ts":"1","bids":[["164.25","1.5","0","1"]],"asks":[]}]})"});
    const auto& bids = store.ctx().get_native_ob(stored.id).side<nom::side::buy>();
    if (store.ctx().updated_instrument != stored.id || bids.size() != 1 ||
        static_cast<const nom::ob::level&>(bids.front()) !=
            nom::ob::level{nom::ob::price{16425, -2}, nom::ob::qty{15, -1}})
        return 1;
    store.respond(nom::event::market_data{{}, R"({"arg":{"channel":"books"},"action":"snapshot",
        "data":[{"ts":"2","bids":[],"asks":[]}]})"});
    if (!bids.empty())
        return 1;

    nom::relay<consumer::sim_assembly> sim(config);
    const auto updated_at = nom::clock::from_ts(123'456);
    sim.ctx().now = updated_at;
    sim.respond(nom::event::sim::start_ob_update{});
    if (sim.ctx().curr_sim_ob().ts != updated_at)
        return 1;
    sim.respond(nom::event::sim::ob_level_update<nom::side::sell>{{nom::ob::price{165}, nom::ob::qty{2}}});
    sim.respond(nom::event::finish_ob_update{});
    if (sim.ctx().updated_instrument != stored.id || sim.ctx().curr_sim_ob().asks.size() != 1)
        return 1;
    sim.ctx().now += std::chrono::microseconds{1};
    sim.respond(nom::event::sim::ob_reset{});
    if (!sim.ctx().curr_sim_ob().asks.empty() || sim.ctx().curr_sim_ob().ts != updated_at)
        return 1;
    sim.respond(nom::event::sim::start_ob_update{});
    sim.respond(nom::event::finish_ob_update{});
    if (sim.ctx().curr_sim_ob().ts != sim.ctx().now)
        return 1;

    const nom::instrument_ptr contract{loaded.value.instrument};
    if (contract->is_valid() || loaded.value.venue != nom::exchange::okx_perp ||
        contract->symbol != nom::symbol{loaded.value.venue, "BTC-USDT-SWAP"})
        return 1;

    loaded.value.instrument.id = nom::inst_id{42};
    const nlohmann::json encoded = loaded.value;
    if (encoded != nom::jcfg::read_config(loaded.location))
        return 1;

    if (fmt::format("{}", contract) != "instrument_ptr{okx_perp.BTC-USDT-SWAP}")
        return 1;

    return fmt::format("{}", *contract) ==
                   "instrument{id=42 symbol=okx_perp.BTC-USDT-SWAP tick_size=0.25 lot_size=1 min_ord_size=2}"
               ? 0
               : 1;
}
