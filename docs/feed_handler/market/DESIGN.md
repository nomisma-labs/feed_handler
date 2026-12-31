# Market Module - Design Rationale

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

The `nom.market` module provides a common foundation for processing market
data across venues and feed types. It lets applications identify venues and
instruments, describe their trading parameters, and access
instrument-specific data efficiently.

**The module preserves venue-specific naming conventions.**

## Exchange

An `exchange` represents a trading venue. **The platform treats `okx_spot` and `okx_perp`
as separate venues even though OKX operates both.** Each venue defines a scope in which
instrument names are unique, without requiring a separate hierarchy of asset classes.

**Extension.** **The platform recognizes only venues listed in
[NOM_MARKET_EXCHANGE_LIST][exchanges].** To add a venue, first append its name
to the list in `src/market/exchange.cppm`. Processing its feed requires
additional work.

## Symbol

A `symbol` pairs a venue with an instrument's native name, as in `okx_spot.BTC-USDT`.
By definition, **the pair `<exchange.symbol-name>` uniquely identifies an instrument
across the platform**, even when different venues use the same instrument name.

The platform uses the native name as is, preserving case and separators. This
eliminates the need for separate internal names and for mappings between
internal and venue-specific names.

Whether instruments traded on different venues are equivalent depends on the intended
trading logic. **The strategy is therefore responsible for matching equivalent
instruments (e.g., for arbitrage).**

## Instrument

An `instrument` holds its symbol, local ID, and three trading parameters. These
are the price increment (`tick_size`), the quantity increment (`lot_size`), and
the minimum order size (`min_ord_size`).

We add parameters as operations require them. This avoids the ongoing cost of fitting
every new listing into a comprehensive product classification.

**Extension.** An `instrument` should hold all the parameters required by the
applications that use it. As application requirements evolve, the set of
parameters will grow accordingly. The extension mechanism remains an open
design question. One possible approach is to accommodate application-specific
properties through a key-value map.

## Instrument ID

An `inst_id` is a flat, zero-based index local to an application instance
and shared across the entire processing pipeline. **Its primary purpose is
to enable efficient selection of instrument-specific data at each stage
of processing.**

Nodes can access instrument-specific data in a vector indexed by `inst_id`.
Once the current instrument is selected at the start of the pipeline, each
subsequent node can access the corresponding data by direct indexing
without repeated symbol lookups. Order books, simulation order books, ledgers,
and other instrument-specific structures can all follow the same pattern.

**Keeping IDs local to the application ensures that the index space is dense.**
An application working with N instruments needs only N entries in each
vector, regardless of the total number of instruments supported by the
platform.

An alternative would be to colocate all data associated with an instrument
in a single structure. While potentially beneficial for memory locality,
this approach introduces a common data layout that depends on the
requirements of all participating components.

A shared index provides a compromise between efficient data access and
component independence. Each component controls the internal representation
of the data it owns.

In [live_feeder][live] and [okx_feed_replay][replay], `instrument_store` assigns
IDs in configuration order. Spot and perpetual instruments share one ID space
even when their updates arrive over separate connections.

**Read next** → [Market module](README.md)


[exchanges]: ../../../src/market/exchange.cppm
[live]: ../../../apps/live_feeder/README.md
[replay]: ../../../apps/okx/okx_feed_replay/README.md

<!-- Reviewed and approved -->