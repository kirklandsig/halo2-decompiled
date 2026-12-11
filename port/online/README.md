<!-- port/online: the offline stand-ins for the console's networking, online
     service and voice libraries, the native networking done so far, their
     tests and the script that runs them. -->

# Networking, online service and voice

The port starts offline: no network, no sign-in, no headset. This folder
holds the code that answers every networking, online service and voice
call the game makes the way a console with no network cable would, and,
family by family, the native code that replaces those answers. Nothing
here is part of the console build, and nothing here changes the game
source.

| File | What it is |
| --- | --- |
| `online_offline.cpp` | The stand-ins: one definition for every function of the three libraries that the game's objects call. There are 148 with the console's socket set and 147 when the compiler layer gives the host's. With `PORT_ONLINE_NATIVE` defined, it leaves out the families that `online_native.cpp` does. |
| `online_native.cpp` | Native networking, built only with `PORT_ONLINE_NATIVE`: the socket calls, and the secure network layer's keys and connections (22 names with the console's socket set, 21 with the host's). Built as a game file is built, so each definition has the game's declaration and decorated name. |
| `online_host.h` | The boundary between the two sides of the native code: plain C calls, with the convention written out, and one structure with the same layout in both ABIs. |
| `online_host.c` | The host side: the same calls carried out on the host's POSIX sockets, plus the host's random source. Built as host code (`RUNTIME_CC` in `build_test.py`). It is empty without `PORT_ONLINE_NATIVE`. |
| `online_offline_test.cpp` | The offline test: calls every stand-in and checks the answers the game depends on. It runs 152 checks with the console's socket set and 151 with the host's. With `PORT_ONLINE_NATIVE` it runs 130, checking that every family not yet native still answers offline. |
| `online_native_test.cpp`, `online_native_test_host.c` | The native test: 64 checks on the loopback interface, making the calls the way the game's callers do. The host file plays the far end of a TCP connection, which the game never does itself. |
| `build_test.py` | Builds the code and the tests: game files with `port/probe.py`'s command, host files with `RUNTIME_CC`. It links them with the host's C library, runs the tests, and lists the names defined. |

The declarations are in `port/platform/xtl_net.h`, `xonline.h` and `xhv.h`.
Beside each family of calls, those headers record what a stand-in must
return and which of the game's functions decide it, and for the native
families, what the native code answers. Read the callers named there
before changing an answer.

## How the stand-ins answer (offline)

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

## The native families

Built with `PORT_ONLINE_NATIVE` (both sides, and `online_offline.cpp`):

- **Sockets.** Each socket call is the host's, and a socket is the host's
  number for it. The game's three kinds are taken: UDP datagrams, the
  console's voice-and-data datagrams (sent as plain UDP), and TCP streams,
  over IPv4 or IPv6. The console's address bytes, option names and
  non-blocking request are translated to the host's. A call that has
  nothing to do yet, or a connection still being made, reports "try
  again". No route to the peer reports "host unreachable". Any other
  failure reports the host's own error number. Writing to a connection
  the far end closed fails without stopping the program. A wait puts a
  failed connection in its error set and a made one in its write set, as
  the game's connection test expects.
- **Keys.** New keys come from the host's random source. The registry
  holds up to 8 keys, the number the game asks for at start-up. It counts
  a key registered twice. Releasing a key that is not registered fails.
- **Connections.** The port has no secure layer of its own: a peer's
  address is its host address, so a connection needs nothing set up.
  Asking for a connection succeeds at once, and every address reports
  "connected".

Everything else still answers offline: the start-up and link calls, the
title address and the address translations, quality-of-service probes,
the online service and voice. Because the link is still reported down,
the game never starts its transport, so in play the port stays offline
even with the native families built in. They are reached only by their
test until the start-up, address and online service families are native
as well.

## The socket set

The game has one place where it waits on sockets: it watches a connection
being made, and gives the wait 0 for the number of sockets to look at. When
the compiler layer has its own C headers, `xtl_net.h` declares the
console's socket set (a count and the sockets), and the port defines the
wait itself. When the layer brings the host's socket set, `xtl_net.h`
sends the game's wait to a port function of its own instead of the host's.
The host's wait would look at no socket when given 0, and its error set
does not report a failed connection.

## Calling convention

The game calls every function of these libraries as a standard call: the
arguments are pushed and the callee removes them. The headers declare each
one that way, so these definitions get the decorated names that the game's
objects reference. That holds whatever default convention the compiler is
given (the port's compiler uses the console build's fast-call default). The
calls between `online_native.cpp` and `online_host.c` are plain C calls
with the cdecl convention written out.

## Running the tests

    python3 port/online/build_test.py                    # the port's compiler (clang, msvc-elf)
    python3 port/online/build_test.py --cc cdecl --std gnu++98
    python3 port/online/build_test.py --compiler gcc
    python3 port/online/build_test.py --tree DIR         # another checkout's layers
    python3 port/online/build_test.py --native           # the native families too

The clang modes need `port/probe.py`. The stand-ins need the system
services header (`port/platform/xtl.h`) for the base status codes. Add
`--host-headers` when the compiler layer reaches the host's C headers.
Output goes to `build/port/online-test/` (or `--tag`): the objects, the
test programs, `build.log`, and `defined.txt`, the generated list of the
names the game-side objects define (`native-defined.txt`: the native ones).

## Linking the port

`online_offline.cpp` is built as a game file. For the native families,
add `-DPORT_ONLINE_NATIVE` to every file here, build `online_native.cpp` as
a game file and `online_host.c` as host code, and link both. Leave the
`*_test.*` files out.
