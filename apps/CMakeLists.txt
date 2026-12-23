# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: MIT
#
# One subdirectory per app (docs/kit/howto.md#an-app). The sandbox holds experiments.

add_subdirectory(instrument_db)
add_subdirectory(htx/htx_feed_replay)
add_subdirectory(crypto_com/crypto_com_feed_replay)
add_subdirectory(coinbase/coinbase_feed_replay)
add_subdirectory(deribit/deribit_feed_replay)
add_subdirectory(okx/okx_feed_replay)
add_subdirectory(okx/live_feeder)
add_subdirectory(sim_feeder)
add_subdirectory(sandbox)
