# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_c2test(okx_feed_tests IMPORT_STD SOURCES feed_handler_test.cxx okx_feed_test.cxx order_book_test.cxx
    DEPS nom::feed_handler)
