/*
 * SRT - Secure, Reliable, Transport
 *
 * OpenStreamBox overhead floor with OSB_SRT_MIN_OHEADBW=200. Built as its own
 * program (test-osb-oheadbw): the variable is set before main() so the
 * library's once-per-process read sees it, and no other test is affected.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <cstdlib>
#include <thread>

#include <gtest/gtest.h>

#include "test_env.h"

#include "netinet_any.h"
#include "srt.h"

namespace {

struct SetFloorBeforeMain
{
    SetFloorBeforeMain() { ::setenv("OSB_SRT_MIN_OHEADBW", "200", 1); }
} set_floor_before_main;

int getOverhead(SRTSOCKET sock)
{
    int value = -1;
    int len = sizeof value;
    EXPECT_EQ(srt_getsockflag(sock, SRTO_OHEADBW, &value, &len), SRT_SUCCESS);
    return value;
}

void setOverhead(SRTSOCKET sock, int value)
{
    EXPECT_NE(srt_setsockflag(sock, SRTO_OHEADBW, &value, sizeof value), SRT_ERROR);
}

void setMaxBW(SRTSOCKET sock, int64_t value)
{
    EXPECT_NE(srt_setsockflag(sock, SRTO_MAXBW, &value, sizeof value), SRT_ERROR);
}

} // namespace

TEST(OsbOverheadFloorSet, CallerConnectedReadsTheFloorAndKeepsIt)
{
    srt::TestInit srtinit;

    MAKE_UNIQUE_SOCK(listener, "osb floor listener", srt_create_socket());
    MAKE_UNIQUE_SOCK(caller, "osb floor caller", srt_create_socket());
    setMaxBW(caller.ref(), 0);
    setOverhead(caller.ref(), 20);
    setOverhead(listener.ref(), 20);
    EXPECT_EQ(getOverhead(caller.ref()), 20) << "the floor applies at connect, not at set";

    srt::sockaddr_any sa = srt::CreateAddr("127.0.0.1", 5762, AF_INET);
    ASSERT_NE(srt_bind(listener.ref(), sa.get(), sa.size()), SRT_ERROR);
    ASSERT_NE(srt_listen(listener.ref(), 1), SRT_ERROR);
    std::thread connector([&] { EXPECT_NE(srt_connect(caller.ref(), sa.get(), sa.size()), SRT_ERROR); });
    SRTSOCKET accepted = srt_accept(listener.ref(), NULL, NULL);
    connector.join();
    ASSERT_NE(accepted, SRT_INVALID_SOCK);

    EXPECT_EQ(getOverhead(caller.ref()), 200);
    int64_t maxbw = -2;
    int len = sizeof maxbw;
    EXPECT_EQ(srt_getsockflag(caller.ref(), SRTO_MAXBW, &maxbw, &len), SRT_SUCCESS);
    EXPECT_EQ(maxbw, 0) << "the floor never changes the bandwidth mode";

    // A later, lower application value is held at the floor.
    setOverhead(caller.ref(), 10);
    EXPECT_EQ(getOverhead(caller.ref()), 200);

    // Listener and accepted sockets keep their own value.
    EXPECT_EQ(getOverhead(listener.ref()), 20);
    EXPECT_EQ(getOverhead(accepted), 20);
    srt_close(accepted);
}

TEST(OsbOverheadFloorSet, AppliedWhenTheConnectStarts)
{
    srt::TestInit srtinit;

    MAKE_UNIQUE_SOCK(caller, "osb floor async caller", srt_create_socket());
    const bool no = false;
    ASSERT_NE(srt_setsockflag(caller.ref(), SRTO_RCVSYN, &no, sizeof no), SRT_ERROR);
    setOverhead(caller.ref(), 20);

    // Nobody listens here; the non-blocking connect only starts.
    srt::sockaddr_any sa = srt::CreateAddr("127.0.0.1", 5763, AF_INET);
    srt_connect(caller.ref(), sa.get(), sa.size());
    EXPECT_EQ(getOverhead(caller.ref()), 200);
}

TEST(OsbOverheadFloorSet, RendezvousIsNotTouched)
{
    srt::TestInit srtinit;

    MAKE_UNIQUE_SOCK(peer, "osb floor rendezvous", srt_create_socket());
    const bool yes = true;
    const bool no = false;
    ASSERT_NE(srt_setsockflag(peer.ref(), SRTO_RENDEZVOUS, &yes, sizeof yes), SRT_ERROR);
    ASSERT_NE(srt_setsockflag(peer.ref(), SRTO_RCVSYN, &no, sizeof no), SRT_ERROR);
    setOverhead(peer.ref(), 20);

    srt::sockaddr_any local = srt::CreateAddr("127.0.0.1", 5764, AF_INET);
    srt::sockaddr_any remote = srt::CreateAddr("127.0.0.1", 5765, AF_INET);
    ASSERT_NE(srt_bind(peer.ref(), local.get(), local.size()), SRT_ERROR);
    srt_connect(peer.ref(), remote.get(), remote.size());
    EXPECT_EQ(getOverhead(peer.ref()), 20);
}

TEST(OsbOverheadFloorSet, FailedCallerThatListensDropsTheFloor)
{
    srt::TestInit srtinit;

    MAKE_UNIQUE_SOCK(sock, "osb floor failed caller", srt_create_socket());
    setOverhead(sock.ref(), 20);
    const int timeout_ms = 300;
    ASSERT_NE(srt_setsockflag(sock.ref(), SRTO_CONNTIMEO, &timeout_ms, sizeof timeout_ms), SRT_ERROR);

    // Bind first so the same port can listen afterwards; nobody answers the connect.
    srt::sockaddr_any local = srt::CreateAddr("127.0.0.1", 5767, AF_INET);
    srt::sockaddr_any nobody = srt::CreateAddr("127.0.0.1", 5768, AF_INET);
    ASSERT_NE(srt_bind(sock.ref(), local.get(), local.size()), SRT_ERROR);
    EXPECT_EQ(srt_connect(sock.ref(), nobody.get(), nobody.size()), SRT_ERROR);
    ASSERT_EQ(srt_getsockstate(sock.ref()), SRTS_OPENED) << "a failed blocking connect leaves the socket open";

    ASSERT_NE(srt_listen(sock.ref(), 1), SRT_ERROR);
    EXPECT_EQ(getOverhead(sock.ref()), 20) << "a listener is not a caller";

    MAKE_UNIQUE_SOCK(caller, "osb floor caller to the former caller", srt_create_socket());
    std::thread connector([&] { EXPECT_NE(srt_connect(caller.ref(), local.get(), local.size()), SRT_ERROR); });
    SRTSOCKET accepted = srt_accept(sock.ref(), NULL, NULL);
    connector.join();
    ASSERT_NE(accepted, SRT_INVALID_SOCK);
    EXPECT_EQ(getOverhead(accepted), 20) << "accepted sockets never inherit the floor";
    srt_close(accepted);
}

#if ENABLE_BONDING
TEST(OsbOverheadFloorSet, GroupMembersGetTheFloor)
{
    srt::TestInit srtinit;

    MAKE_UNIQUE_SOCK(listener, "osb floor group listener", srt_create_socket());
    MAKE_UNIQUE_SOCK(group, "osb floor group", srt_create_group(SRT_GTYPE_BROADCAST));
    const int allow = 1;
    ASSERT_NE(srt_setsockflag(listener.ref(), SRTO_GROUPCONNECT, &allow, sizeof allow), SRT_ERROR);
    setOverhead(group.ref(), 20);

    srt::sockaddr_any sa = srt::CreateAddr("127.0.0.1", 5766, AF_INET);
    ASSERT_NE(srt_bind(listener.ref(), sa.get(), sa.size()), SRT_ERROR);
    ASSERT_NE(srt_listen(listener.ref(), 1), SRT_ERROR);
    SRTSOCKET accepted = SRT_INVALID_SOCK;
    std::thread acceptor([&] { accepted = srt_accept(listener.ref(), NULL, NULL); });
    const SRTSOCKET member = srt_connect(group.ref(), sa.get(), sa.size());
    acceptor.join();
    ASSERT_NE(member, SRT_INVALID_SOCK);
    ASSERT_NE(accepted, SRT_INVALID_SOCK);

    EXPECT_EQ(getOverhead(member), 200);
    // The group handle reports the value set on the group, not its members'.
    EXPECT_EQ(getOverhead(group.ref()), 20);
    srt_close(accepted);
}
#endif
