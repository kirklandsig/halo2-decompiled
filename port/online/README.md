<!-- port/online: the offline stand-ins for the console's networking, online
     service and voice libraries, their test and the script that runs it. -->

# Offline stand-ins

The port starts offline: no network, no sign-in, no headset. This folder
holds the code that answers every networking, online service and voice
call the game makes the way a console with no network cable would. It
replaces those three console libraries until a native implementation
exists. Nothing here is part of the console build, and nothing here changes
the game source.

| File | What it is |
| --- | --- |
| `online_offline.cpp` | The stand-ins: one definition for every function of the three libraries that the game's objects call: 148 with the console's socket set, 146 when the compiler layer gives the host's. |
| `online_offline_test.cpp` | The test: calls every stand-in at least once and checks the answers the game depends on. It runs 152 checks, or 150 when the compiler layer supplies the host's socket set instead of the console's. |
| `build_test.py` | Builds the stand-ins and the test the same way a game file is built (`port/probe.py`'s command), links them with the host's C library, runs the test, and lists the names the stand-ins define. |

The declarations are in `port/platform/xtl_net.h`, `xonline.h` and `xhv.h`.
Beside each family of calls, those headers record what a stand-in must
return and which of the game's functions decide it. The stand-ins follow
those notes. Read the callers named there before changing an answer.

## How they answer

- The network link is reported down. The game starts its transport only
  when the link is up, so the transport, sign-in and every online task
  never start.
- The calls that start the three services fail if they are ever reached.
- The game asks for random bytes even offline (for session ids). The
  stand-in fills every byte from a generator of its own, so the game's own
  random sequence is left alone. It never hands back all zeros, because
  one caller asks again until it gets a nonzero value.
- No socket is ever opened, and every socket call fails. The reason
  reported is "host unreachable", never "try again". The byte-order calls
  really swap the bytes.
- The online service reports no accounts on the machine and nobody signed
  in. Every call that would start a task fails and returns no task, and
  the game then frees its task slot. The check for whether a record
  belongs to this game answers no, because offline there are no friends,
  presence records or messages to ask about.
- Voice: creating the engine succeeds and returns a static stand-in
  engine. It reports no headset and no remote talkers, and nobody talking.
  Voice mail playback and recording fail. On success the game would wait
  for a callback that the stand-in never makes.

## Calling convention

The game calls every function of these libraries as a standard call: the
arguments are pushed and the callee removes them. The headers declare each
one that way, so these definitions get the decorated names that the game's
objects reference. That holds whatever default convention the compiler is
given (the port's compiler uses the console build's fast-call default).

## Running the test

    python3 port/online/build_test.py                    # the port's compiler (clang, msvc-elf)
    python3 port/online/build_test.py --cc cdecl --std gnu++98
    python3 port/online/build_test.py --compiler gcc
    python3 port/online/build_test.py --tree DIR         # another checkout's layers

The clang modes need `port/probe.py`. The stand-ins need the system
services header (`port/platform/xtl.h`) for the base status codes. Add
`--host-headers` when the compiler layer reaches the host's C headers.
Output goes to `build/port/online-test/`: the objects, the test program,
`build.log`, and `defined.txt`, the generated list of the names the
stand-ins define.
