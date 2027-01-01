# Feed handler documentation

## Design and workflows

- [feed_handler/DESIGN.md](feed_handler/DESIGN.md)
  - [Instrument store](feed_handler/DESIGN.md#instrument-store) and
    [feed sources](feed_handler/DESIGN.md#feed-sources)
  - [Venue-specific feed processing](feed_handler/DESIGN.md#venue-specific-feed-processing)
    - [Feed parser](feed_handler/DESIGN.md#feed-parser)
    - [Order book representation](feed_handler/DESIGN.md#order-book-representation)
    - [Native order book builder](feed_handler/DESIGN.md#native-order-book-builder)
  - [Common feed representation](feed_handler/DESIGN.md#common-feed-representation)
    and [simulation order book](feed_handler/DESIGN.md#simulation-order-book)
- [feed_handler/README.md](feed_handler/README.md)
  - [Components](feed_handler/README.md#components) and
    [OKX feed handler diagram](feed_handler/README.md#okx-feed-handler)
  - [Integration options](feed_handler/README.md#integration-options)
  - [Parser and builder workflow](feed_handler/README.md#feed-parser-and-ob-builder-workflow)
    - [Parse an OKX message](feed_handler/README.md#parsing-okx-market-data)
    - [Update the native order book and publish events](feed_handler/README.md#building-the-native-order-book-and-publishing-events)
  - [Reconstruct the simulation order book](feed_handler/README.md#simulation-order-book)

## Market model

- [market/DESIGN.md](https://github.com/nomisma-labs/market/blob/master/docs/market/DESIGN.md)
  - [Exchanges](https://github.com/nomisma-labs/market/blob/master/docs/market/DESIGN.md#exchange) and
    [venue-specific symbols](https://github.com/nomisma-labs/market/blob/master/docs/market/DESIGN.md#symbol)
  - [Instrument parameters](https://github.com/nomisma-labs/market/blob/master/docs/market/DESIGN.md#instrument) and
    [application-local IDs](https://github.com/nomisma-labs/market/blob/master/docs/market/DESIGN.md#instrument-id)
- [market/README.md](https://github.com/nomisma-labs/market/blob/master/docs/market/README.md)
  - [Configure an instrument in JSON](https://github.com/nomisma-labs/market/blob/master/docs/market/README.md#configuration)
  - [Instrument identity and handle lifetime](https://github.com/nomisma-labs/market/blob/master/docs/market/README.md#identity-and-lifetime)
  - [Price and quantity precision](https://github.com/nomisma-labs/market/blob/master/docs/market/README.md#price-and-quantity-precision)

## Node reference

| Guide                                                                | What to look up                                                                                                                                                                                                                                                                    |
| -------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| [market/instrument_store.md][store]                                  | [Instrument configuration][store-config], [lookup by symbol or ID][store-lookup], and [ID assignment][store-ids]                                                                                                                                                                   |
| [feed_handler/feed_handler.md](feed_handler/feed_handler.md)         | [Feed selection](feed_handler/feed_handler.md#feed-selection) and [native book access](feed_handler/feed_handler.md#exposed-context)                                                                                                                                               |
| [sim_feed_handler](../apps/sim_feeder/README.md)                     | [Replay subscriptions](../apps/sim_feeder/README.md#subscriptions) and [routing by exchange](../apps/sim_feeder/README.md#replay-assembly)                                                                                                                                         |
| [feed_handler/file_feeder.md](feed_handler/file_feeder.md)           | [Capture folders and replay limits](feed_handler/file_feeder.md#configuration), [input files](feed_handler/file_feeder.md#capture-input), and [replay order for records with the same timestamp](feed_handler/file_feeder.md#replay-order)                                         |
| [feed_handler/okx_feed_parser.md](feed_handler/okx_feed_parser.md)   | [Lifetime of borrowed fields](feed_handler/okx_feed_parser.md#exposed-context), [OKX notifications](feed_handler/okx_feed_parser.md#emitted-events), and [a sample snapshot](feed_handler/okx_feed_parser.md#internal-logic)                                                       |
| [feed_handler/okx_ob_builder.md](feed_handler/okx_ob_builder.md)     | [Enable level updates](feed_handler/okx_ob_builder.md#configuration), [read the native book](feed_handler/okx_ob_builder.md#exposed-context), and [handle platform events](feed_handler/okx_ob_builder.md#emitted-events)                                                          |
| [feed_handler/sim_ob_builder.md](feed_handler/sim_ob_builder.md)     | [Apply snapshots and updates](feed_handler/sim_ob_builder.md#processed-events), [print a book](feed_handler/sim_ob_builder.md#printing-a-book), and [compare it with the native book](feed_handler/sim_ob_builder.md#internal-logic)                                               |

[store]: https://github.com/nomisma-labs/market/blob/master/docs/market/instrument_store.md
[store-config]: https://github.com/nomisma-labs/market/blob/master/docs/market/instrument_store.md#configuration
[store-lookup]: https://github.com/nomisma-labs/market/blob/master/docs/market/instrument_store.md#exposed-context
[store-ids]: https://github.com/nomisma-labs/market/blob/master/docs/market/instrument_store.md#internal-logic

## Examples

- [market/apps/instrument_db/README.md](https://github.com/nomisma-labs/market/blob/master/apps/instrument_db/README.md)
  shows how to inspect instrument definitions before the store assigns IDs.
- [apps/live_feeder/README.md](../apps/live_feeder/README.md)
  - [Live assembly diagram](../apps/live_feeder/README.md#live-assembly)
  - [Run the example](../apps/live_feeder/README.md#run-the-example) and
    [select feeds and channels](../apps/live_feeder/README.md#select-feeds-and-channels)
  - [Exchange-specific behavior](feed_handler/feed_handler.md#exchange-specific-behavior)
  - [Add `nom::feed_handler` to an assembly](../apps/live_feeder/README.md#using-nomfeed_handler)
    and [receive updates](../apps/live_feeder/README.md#receiving-updates)
- [apps/sim_feeder/README.md](../apps/sim_feeder/README.md)
  shows how to [replay the sample captures](../apps/sim_feeder/README.md#run) from OKX and Deribit together.
- [apps/okx/okx_feed_replay/README.md](../apps/okx/okx_feed_replay/README.md)
  - [View the replay assembly diagram](../apps/okx/okx_feed_replay/README.md#replay-assembly)
    and [interpret the output](../apps/okx/okx_feed_replay/README.md#reading-the-output)
  - [Run the sample captures](../apps/okx/okx_feed_replay/README.md#run-the-sample-captures)
    and [follow one snapshot](../apps/okx/okx_feed_replay/README.md#follow-one-snapshot)
- [apps/deribit/deribit_feed_replay/README.md](../apps/deribit/deribit_feed_replay/README.md)
  - [Run the replay](../apps/deribit/deribit_feed_replay/README.md#run)
    and [interpret Deribit messages](../apps/deribit/deribit_feed_replay/README.md#deribit-messages)

## Build and development

- [kit/build.md](kit/build.md) covers the [toolchain](kit/build.md#toolchain),
  [presets](kit/build.md#presets), [tests](kit/build.md#tests), and
  [installation](kit/build.md#install-and-use).
- [kit/howto.md](kit/howto.md) shows how to add a [module](kit/howto.md#a-module),
  an [application](kit/howto.md#an-app), or a [unit test suite](kit/howto.md#a-unit-test-suite).
- [kit/conventions.md](kit/conventions.md) covers naming and source layout.
- [kit/README.md](kit/README.md) lists all shared development guides.

<!-- Reviewed and approved -->