# OpenStreamBox patches

This branch is a downstream build of `libsrt1.5-ceralive` 1.5.7+ceralive.2
(tag `srt-v1.5.7+ceralive.2`). It adds one opt-in change and is packaged as
`1.5.7+ceralive.2+osb1`. With the switch below unset, the library behaves
exactly like 1.5.7+ceralive.2.

The CeraLive scope rule (`AGENTS.md`: no C/C++ work beyond the documented
patch set) applies to the CeraLive fork. This branch is a separate downstream
build that carries one more patch; it is documented here rather than in
`CERALIVE-PATCHES.md`, and nothing in it is offered to CeraLive or upstream.

## Overhead floor for caller sockets (`OSB_SRT_MIN_OHEADBW`)

- **Commits:** `2794bf62` (the floor), `c6c962f0` (range above 100), `49676933`
  (cap at 200, tests, log levels), `aff08c36` (no-logging build), and the commit
  that drops the floor when a socket that failed to connect starts listening.
- **Type:** process-wide environment switch, **default off**. No new socket
  option and no public API change. The library exports its internal C++
  symbols, so `srt::parseMinOverheadBW(char const*)`,
  `srt::CUDT::applyOverheadFloor(bool)` and `srt::CUDT::dropOverheadFloor()` are
  added to the export table; nothing is
  removed or changed, so the ABI stays backward compatible.
- **Where:** `srtcore/core.cpp` (`srt::parseMinOverheadBW()`, `minOverheadBW()`,
  `CUDT::applyOverheadFloor()`, called from `CUDT::startConnect()` and
  `CUDT::setOpt()`, `CUDT::dropOverheadFloor()` from `CUDT::setListenState()`),
  `srtcore/core.h`, `test/test_osb_oheadbw.cpp` (parsing and
  default off, in `test-srt`), `test/test_osb_oheadbw_floor.cpp` (the floor, in
  its own program `test-osb-oheadbw`, because the variable is read once per
  process).

**What.** When the environment variable `OSB_SRT_MIN_OHEADBW` holds a whole
number from 5 to 200, every caller socket in that process uses at least that
`SRTO_OHEADBW` percentage. A higher value the application sets is kept. The
floor is applied when `srt_connect()` starts and again whenever the application
changes `SRTO_OHEADBW` on that socket later. Listener, accepted and rendezvous
sockets are not touched; members of a socket group are callers and get the
floor. If a connect fails and the application then makes the same socket
listen, the floor is dropped and the application's value restored, so accepted
sockets never inherit it. The variable is read once per process; an empty or unset variable
disables the floor, and a malformed or out-of-range value is logged as an error
and ignored.

**Why.** In live mode with `SRTO_MAXBW` 0, the sender paces everything it sends,
retransmissions included, at the measured input rate plus `SRTO_OHEADBW`
percent. A sender that sets 20 % can resend at most about a fifth of the stream
rate. Over a bonded path, when one link dies, the packets already sent into it
must all be resent over the survivors before the receiver's latency runs out;
with a 20 % budget, a few seconds of feed into a dead link turns into lost
frames. The application may not expose `SRTO_OHEADBW` as a setting, so the
floor lets an operator raise the retransmission budget without rebuilding the
application.

**Values above 100.** `srt_setsockflag()` accepts 5 to 100; the floor goes to
200 on purpose. While a bonded link is dead but still fed, it also swallows part
of the retransmissions, and in testing 100 % still lost frames where 200 % did
not. 200 is the highest value tested. An application that reads such a value
back and sets it again gets the usual range error, and the floor stays.

**Effect and readback.** `srt_getsockflag(SRTO_OHEADBW)` on the socket returns
the effective value (on the member sockets for a group; the group handle
reports what was set on the group). `SRTO_OHEADBW` only shapes pacing in the
relative mode, so the warning written once per socket when the floor raises it
at connect also names the `SRTO_MAXBW` mode:

```
OSB_SRT_MIN_OHEADBW=200: overhead raised from 20% to 200%, maxbw 0 (relative to the measured input rate)
```

Re-applications after connect are logged at note level and the no-change case at
debug level. With `SRTO_MAXBW` -1 (unlimited) or a fixed value the floor changes
the reported option but not the pacing. In the relative mode, `srt_bstats()`
reports the resulting ceiling as `mbpsMaxBW` (input rate × (1 + overhead / 100)).

**Cost.** The floor raises the sender's peak rate only while it has
retransmissions queued, up to the pacing ceiling above; in steady state it
sends the input rate as before.

**Upgrades.** `1.5.7+ceralive.2+osb1` sorts below any later CeraLive release
(`1.5.7+ceralive.3`), so with a CeraLive package source active an upgrade
replaces this build and the floor silently stops working. Hold or pin the
package where the floor is enabled.

## Releases

| Version | Base | Tag | Debian package | ABI |
| --- | --- | --- | --- | --- |
| `1.5.7+ceralive.2+osb1` | `srt-v1.5.7+ceralive.2` (`d487b133`) | none (branch `osb/release/srt-v1.5.7-ceralive.2-osb1`) | `libsrt1.5-ceralive_1.5.7+ceralive.2+osb1_arm64.deb` (arm64 only) | backward compatible with 1.5.7+ceralive.2 (three internal symbols added) |
