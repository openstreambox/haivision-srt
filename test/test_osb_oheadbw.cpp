/*
 * SRT - Secure, Reliable, Transport
 *
 * OpenStreamBox overhead floor (OSB_SRT_MIN_OHEADBW): value parsing, and the
 * default-off behaviour of this test program, which never sets the variable.
 * The floor itself is tested in test_osb_oheadbw_floor.cpp, a program of its
 * own, because the variable is read once per process.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <cstdlib>
#include <thread>

#include <gtest/gtest.h>

#include "test_env.h"

#include "core.h"
#include "netinet_any.h"
#include "srt.h"

TEST(OsbOverheadFloor, ParsesOnlyWholeNumbersInRange)
{
    EXPECT_EQ(srt::parseMinOverheadBW(NULL), 0);
    EXPECT_EQ(srt::parseMinOverheadBW(""), 0);
    EXPECT_EQ(srt::parseMinOverheadBW("5"), 5);
    EXPECT_EQ(srt::parseMinOverheadBW("50"), 50);
    EXPECT_EQ(srt::parseMinOverheadBW("100"), 100);
    EXPECT_EQ(srt::parseMinOverheadBW("200"), 200);

    EXPECT_EQ(srt::parseMinOverheadBW("4"), 0);
    EXPECT_EQ(srt::parseMinOverheadBW("0"), 0);
    EXPECT_EQ(srt::parseMinOverheadBW("201"), 0);
    EXPECT_EQ(srt::parseMinOverheadBW("-50"), 0);
    EXPECT_EQ(srt::parseMinOverheadBW("+50"), 0);
    EXPECT_EQ(srt::parseMinOverheadBW(" 50"), 0);
    EXPECT_EQ(srt::parseMinOverheadBW("50 "), 0);
    EXPECT_EQ(srt::parseMinOverheadBW("50%"), 0);
    EXPECT_EQ(srt::parseMinOverheadBW("abc"), 0);
    EXPECT_EQ(srt::parseMinOverheadBW("0x32"), 0);
    EXPECT_EQ(srt::parseMinOverheadBW("99999999999999999999999"), 0);
}

TEST(OsbOverheadFloor, UnsetLeavesCallerAsConfigured)
{
    if (::getenv("OSB_SRT_MIN_OHEADBW") != NULL)
        GTEST_SKIP() << "OSB_SRT_MIN_OHEADBW is set in this environment";

    srt::TestInit srtinit;

    MAKE_UNIQUE_SOCK(listener, "osb floor listener", srt_create_socket());
    MAKE_UNIQUE_SOCK(caller, "osb floor caller", srt_create_socket());
    const int64_t maxbw = 0;
    const int oheadbw = 20;
    ASSERT_NE(srt_setsockflag(caller.ref(), SRTO_MAXBW, &maxbw, sizeof maxbw), SRT_ERROR);
    ASSERT_NE(srt_setsockflag(caller.ref(), SRTO_OHEADBW, &oheadbw, sizeof oheadbw), SRT_ERROR);

    srt::sockaddr_any sa = srt::CreateAddr("127.0.0.1", 5761, AF_INET);
    ASSERT_NE(srt_bind(listener.ref(), sa.get(), sa.size()), SRT_ERROR);
    ASSERT_NE(srt_listen(listener.ref(), 1), SRT_ERROR);
    std::thread connector([&] { EXPECT_NE(srt_connect(caller.ref(), sa.get(), sa.size()), SRT_ERROR); });
    SRTSOCKET accepted = srt_accept(listener.ref(), NULL, NULL);
    connector.join();
    ASSERT_NE(accepted, SRT_INVALID_SOCK);

    int value = 0;
    int len = sizeof value;
    ASSERT_EQ(srt_getsockflag(caller.ref(), SRTO_OHEADBW, &value, &len), SRT_SUCCESS);
    EXPECT_EQ(value, 20);
    srt_close(accepted);
}
