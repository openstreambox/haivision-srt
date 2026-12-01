# OpenStreamBox patches

This branch is a downstream build of `libsrt1.5-ceralive` 1.5.7+ceralive.2
(tag `srt-v1.5.7+ceralive.2`). It adds one opt-in change and is packaged as
`1.5.7+ceralive.2+osb1`. With the switch below unset, the library behaves
exactly like 1.5.7+ceralive.2.

## Overhead floor for caller sockets (`OSB_SRT_MIN_OHEADBW`)

**What.** When the environment variable `OSB_SRT_MIN_OHEADBW` holds a whole
number from 5 to 1000, every caller socket in that process uses at least that
`SRTO_OHEADBW` percentage. A higher value the application sets is kept. The
floor is applied when `srt_connect()` starts and again whenever the application
changes `SRTO_OHEADBW` on that socket later. Listener, accepted and rendezvous
sockets are not touched. The variable is read once per process; an empty or
unset variable disables the floor, and a malformed value is logged as an error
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

**Values above 100.** `srt_setsockflag()` accepts 5 to 100; the floor goes
further on purpose. While a bonded link is dead but still fed, it also swallows
part of the retransmissions, so recovering a few seconds of feed can need more
than the stream rate again. An application that reads such a value back and
sets it again gets the usual range error.

**Effect and readback.** `srt_getsockflag(SRTO_OHEADBW)` returns the effective
value. `SRTO_OHEADBW` only shapes pacing in the relative mode, so the log line
written when the floor raises a socket also names the `SRTO_MAXBW` mode:

```
OSB_SRT_MIN_OHEADBW=50: overhead raised from 20% to 50%, maxbw 0 (relative to the measured input rate)
```

With `SRTO_MAXBW` -1 (unlimited) or a fixed value the floor changes the reported
option but not the pacing. In the relative mode, `srt_bstats()` reports the
resulting ceiling as `mbpsMaxBW` (input rate × (1 + overhead / 100)).

**Where.** `srtcore/core.cpp` (`minOverheadBW()`, `CUDT::applyOverheadFloor()`,
called from `CUDT::startConnect()` and `CUDT::setOpt()`), `srtcore/core.h`.

**Cost.** The floor raises the sender's peak rate only while it has
retransmissions queued; in steady state it sends the input rate as before.
