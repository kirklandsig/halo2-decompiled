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
| `online_native.cpp` | Native networking, built only with `PORT_ONLINE_NATIVE`: start-up and the link, the title address, the socket calls, the secure network layer's keys, addresses and connections, the quality-of-service probes between machines, and the online service's start-up (33 names with the console's socket set, 32 with the host's). Built as a game file is built, so each definition has the game's declaration and decorated name. |
| `online_host.h` | The boundary between the two sides of the native code: plain C calls, with the convention written out, and two structures with the same layout in both ABIs (an address, and the header in front of each datagram). |
| `online_host.c` | The host side: the same calls carried out on the host's POSIX sockets, the port's network settings (see below), and the host's random source. Built as host code (`RUNTIME_CC` in `build_test.py`). It is empty without `PORT_ONLINE_NATIVE`. |
| `online_offline_test.cpp` | The offline test: calls every stand-in and checks the answers the game depends on, and the record of online service calls (below). It runs 158 checks with the console's socket set and 157 with the host's. With `PORT_ONLINE_NATIVE` it runs 125, checking that every family not yet native still answers offline. |
| `online_service_calls.h` | The online service stand-ins that record their calls, by address and name, for the tests that read the record. |
| `online_service_test.cpp`, `online_service_test.py` | The online service past start-up, through the game's own code: one copy of the whole game with the switch on starts up with its link up, makes every sign-in, presence and service call it makes after start-up, the way its screens and frame make them, and checks that each answer leaves it offline cleanly (66 checks). The script builds it with `system_link_test.py`'s steps and runs it. |
| `online_native_test.cpp`, `online_native_test_host.c` | The native test: 142 checks on the loopback interface, making the calls the way the game's callers do, including a session's host and a client in two processes and the system link broadcasts. The host file plays the far end of a TCP connection, which the game never does itself, sets the port's settings and starts the second process. |
| `system_link_test.cpp`, `system_link_test_host.c`, `system_link_test.py` | The system link test: copies of the whole game (`port/link.py --online-native`) find each other on the loopback network through the game's own code, a host's session answering a client's system link search. In join mode the client then joins the session as the network squad browser does, with stand-ins for three pieces the port build lacks (named in the test and below). The script links the game, builds the test in place of the port's start-up (its `build_program`, which the online service and game tests use too), and runs five copies. `system_link_test_host.c` is the whole-game tests' host side (sleeping, the clock, files, and a fault report that names every code address on the stack, which the game test uses). |
| `system_link_game_test.cpp`, `system_link_game_test.py` | A system link game started through the game's own code, as far as two copies of the port get into loading it, with the game's maps on their `d:` drive (the user's own copy, read only). Both copies run the game's whole start-up and its main loop's pass without the drawing; a third copy loads the main menu as the game does first. Each prints the steps it reaches and a `stop:` line where it stops (below). |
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

- **Start-up and the link.** The link is up whenever the port has a host
  address (see the settings below), and down without one; then the game
  stays offline, as the stand-ins leave it. The three start-up calls the
  game makes when the link comes up (the secure layer's, the sockets'
  and the online service's) all succeed, so the game starts its
  transport. The secure layer's start-up takes the number of keys and
  peers the game asks for (8 and 40). Clean-up drops every key and peer.
- **The title address.** A machine's console address is made from its
  host address and the port base: the host address, no online address,
  the base where the online port goes, and the host address and base
  again as the hardware address, which the game uses as the machine's
  name. Two copies of the port that can reach each other cannot have both
  the same host address and the same base, so the name is never shared.
- **Secure addresses.** The game takes only an address whose first byte
  is 0 as a peer's, and treats 127.0.0.1 as its own. So turning a console
  address into the address to send to gives 127.0.0.1 for the machine's
  own address, and for any other a secure address of the port's own,
  0.x.y.z, one per peer (an association: the peer's console address and
  the key it was made under). It needs the key to be registered. Turning
  a secure address back gives the peer's console address and key, whole,
  which is what the game needs to find a peer it has only received a
  packet from. Releasing the last registration of a key drops the peers
  made under it.
- **Datagrams.** Each one the port sends carries a short header in
  front: a marker, whether it went to a secure address, the sender's
  console address and, if so, the key. To a secure address it goes to the
  peer's host address; any other address is taken as it is. The far end
  drops a datagram without the header, and a secure one whose key is not
  registered there. For a secure one it makes (or finds) its own
  association for the sender and gives the game that secure address as
  the sender; for any other it gives the host address. The game's
  datagram ports are the host's less the base, at both ends.
- **Sockets.** Each socket call is the host's, and a socket is the host's
  number for it. The game's three kinds are taken: UDP datagrams, the
  console's voice-and-data datagrams (sent as plain UDP), and TCP streams,
  over IPv4 or IPv6. The console's address bytes, option names and
  non-blocking request are translated to the host's. Streams carry no
  header, and their ports are taken as they are; one to a peer's secure
  address goes to the peer's host address. A call that has nothing to do
  yet, or a connection still being made, reports "try again". No route to
  the peer, including an unknown secure address, reports "host
  unreachable". Any other failure reports the host's own error number.
  Writing to a connection the far end closed fails without stopping the
  program. A wait puts a failed connection in its error set and a made
  one in its write set, as the game's connection test expects.
- **Keys.** New keys come from the host's random source. The registry
  holds up to 8 keys. It counts a key registered twice. Releasing a key
  that is not registered fails.
- **Connections.** A known peer's secure address, and 127.0.0.1, connect
  at once and report "connected". Any other address does not.
- **Quality-of-service probes.** Each copy of the port answers probes
  itself, on the game port 1002 (one the game does not use) plus the
  base, for the keys the game listens under, with the data and rate it
  set. A lookup sends its probes at once; its result fills in as the
  answers are read, which happens each time the game polls the link
  (every frame). A target completes when all its probes are answered, or
  after 2 seconds, so a lookup always completes. Round trips count to the
  frame an answer is read in. The port measures no bandwidth: a result
  gives the lookup's rate up and the target's rate down.
- **Broadcasts.** The game broadcasts on its port 1001 to
  255.255.255.255: the system link search's query, and a host's answer.
  The port sends each to the host's broadcast address for its network
  instead (the loopback network's, 127.255.255.255, when the host address
  is a 127 one), marked plain, once for its own base and once for each
  other base the settings list, so copies of the port on one machine hear
  each other. It succeeds when one of them is sent. The game's socket must
  allow broadcasts, as its own does.
- **The online service's start-up and clean-up** succeed. Every other
  online call still answers offline, so sign-in fails and nobody is
  signed in (next section).

Everything else still answers offline: the online service past its
start-up (including the address of its servers and its own probe) and
voice. With the switch on and a host address, the game
starts its transport, and system link play between copies of the port
reaches the native code.

## The online service past start-up

With the switch on, the transport starts, so the online service calls the
game makes after start-up reach the stand-ins, where offline they never
did. Each stand-in's comment in `online_offline.cpp` names the game
functions that read its answer and what they do with it. What the game
does after start-up, as `online_service_test.cpp` checks it:

- **Its frames** (the network update, which runs the online tasks' update
  every frame) make no online service call: the tasks' update runs only
  with a sign-in task.
- **Sign-in** (the slot profile's sign-in, `function_6c8b0`) calls
  the online sign-in call, which fails and hands back no task. The game frees the
  task slot it took, keeps no sign-in task and returns NONE, so the
  profile runs its "sign-in failed" path. Pressing it again does the same;
  nothing piles up. Sign-out needs a sign-in task and makes no call.
- **Accounts and users**: the gamertag screen's account list is empty
  (the account list call: success, 0 accounts), the signed-in users are four cleared
  records (the signed-in users call: null), and no invitation was accepted
  outside the game (the start prompt screen).
- **Presence**: a game's name shows as "?", and no friend's, presence
  record's or message's game is this one, so an invitation is never "to
  this game". The presence task, the notifications and the presence
  state are behind the sign-in test and make no call.
- **The services** (friends, messages, mute lists, feedback, new content,
  statistics, arbitration, the server list, address translation, the
  service connection) are all behind the sign-in test and make no call.
  Storage asks for its server path first, which fails, so its helpers
  return their error 1 and start no task.

After all of it nobody is signed in, no online task is in use and the
transport is still up.

The record: each online service stand-in notes its own address the first
time it is called and counts every call. `port_online_offline_calls` (a C
function, the host's convention) copies the record out and can empty it;
`online_service_calls.h` names the addresses. It adds no name to the
objects but that function.

## A system link game, as far as it goes

`system_link_game_test.py` runs three copies of the whole game, each with
the game's maps on its `d:` drive, its own port base and its own drive
folders (deleted after the run). All three take the game's own way in:
the main menu is loaded first (`--way-in direct` leaves it out, as round
228 had to). Each copy runs 10 s of frames in the map, in which its game
time must advance. Where they stop, in order (round 230; the game source
has had round 229's first stop, `c_interface_450c94`'s slots 7 and 8,
since 2026-12-12, and lane 4's graphics device member is on main):

1. **The main menu loads** (the first copy: 3 of 3 checks), and **the way
   to the game works** on the host and the client: the whole start-up,
   the main menu (its network stage makes the connections), a new
   profile on controller 0, the host's session, the client's search and
   join (two members, two players), the level tables, the map and a
   default variant, the map copied into each machine's cache, the
   countdown, the in-game state, and the map loaded on both. The client
   runs 10 s in the map (11 of 12 checks), but its game time stays at 0
   while the host is down.
2. **The host's connections** (the game source, `include/unknown_08ad30.h`).
   The matched 0x96ed0 calls slots 3, 8 and 9 of its owner, a
   `c_entry_table`, whose class puts five virtual functions (`slot0` to
   `slot4`) in front of the ones those slots should reach; the stack
   drifts, and the host jumps to a data address in its first frames in
   the map. Retail's table for the class (0x450d60) has 16 slots: the
   five entries ahead of it are slots 3 to 7 of the link connection's own
   client (`c_base_450d40`, 0x450d40), and the three after it are the
   world watcher's slots 0 to 2 (0x450da0). The header change that puts
   them there waits for the game source's owners; with it the game's own
   clients have the eight slots, and the test's own-client stand-in can
   go (`--game-own-clients` leaves it out).
3. **The host's player motion** (the game source, the physics library's
   capsule). The capsule that 0x2de0a0 builds (`c_z_capsule_temp`,
   `include/unknown_0a9f20.h`) declares 5 virtual slots, but retail's
   table for it (0x455458) has the 16 of `c_part_c`
   (`include/physics_part_tables.h`); the placed shape's constructor
   (0x312800) calls slot 5, the shape's type, and the host calls address
   0 (every run).
4. **The client's animation pass** (the game source,
   `src/unknown_279d80.cpp`). `function_288bd0` reads `g_502430` with
   aligned SSE loads; retail has it at 0x502430, a multiple of 16, and the
   port's image does not align it (every run).
5. **The physics library's contact listener** (the game source,
   `src/unknown_2da9f0.cpp`). `interface_b_2da9f0::slot_1` takes no
   argument, but retail's entry (0x412278) is 0x72c70, which removes one,
   and the world's contact events (0x3183b0) pass one; each call leaves
   the stack 4 bytes off and the caller returns to a stack address (both
   copies, in some runs: whenever a contact goes away).
6. **The physics solver's scratch area** (the game source, the host
   seen): `function_31c100` writes through `g_484b38`, which retail's
   start-up makes through a registration (record 0x466dd8, create
   function 0x3724b0) that the source does not have, nor the two after it
   (0x466de4, 0x466df0); in some runs.
7. **The physics solver's licence check** (a decision for the
   maintainers): the solver (0x31c940) checks it once, and
   `function_31c7d0` reads the licence data the source leaves out on
   purpose (null); both copies stop there in some runs.

In a scratch copy with all of these answered, every run passed (11 of
11, three of them with the game's own clients): both copies' game time
advances in the map (590 to 598 ticks in 10 s).

## Settings

Read from the environment at the first networking call, and again each
time the secure layer starts up:

- `PORT_ONLINE_ADDRESS`: the host's IPv4 address to use, in dotted form,
  or `off` for none (the link stays down). Without it, the port uses the
  first IPv4 interface that is up and running and is not the loopback
  one, and looks again at most once a second.
- `PORT_ONLINE_PORT_BASE`: added to every datagram port the game uses
  (its ports 1000 to 1006 are below the ports any program may take), and
  to the port's own QoS port, 1002. 30000 by default, so the game's ports
  are 31000 to 31006 on the host.
  Copies of the port that play together need the same base, unless they
  only reach each other through secure addresses, which carry the base.
- `PORT_ONLINE_BROADCAST`: where a broadcast goes, an IPv4 address in
  dotted form. Without it: 127.255.255.255 when the host address is a
  127 one, otherwise the broadcast address of the interface that has the
  host address (255.255.255.255 if it has none), looked up at most once a
  second.
- `PORT_ONLINE_LINK_BASES`: the bases of other copies of the port on the
  same network, a comma list (for copies on one machine, which each need
  a base of their own). A broadcast goes to each of them as well as to the
  copy's own base. Entries that are not numbers up to 65535 are skipped.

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

The native test sets its own settings (127.0.0.1, and a base per
process); it needs no network beyond the loopback interface.

    python3 port/online/system_link_test.py              # link the game, build, run five copies
    python3 port/online/system_link_test.py --reuse      # keep an earlier link (build/port/online-system-link)
    python3 port/online/system_link_test.py --no-join    # discovery only
    python3 port/online/online_service_test.py           # the online service past start-up (one copy)
    python3 port/online/online_service_test.py --reuse   # on the same link as the system link test
    python3 port/online/system_link_game_test.py --drive-d DIR --reuse   # a system link game (the maps in DIR/maps)
    python3 port/online/system_link_game_test.py --drive-d DIR --way-in direct   # without the main menu (round 228's way)
    python3 port/online/system_link_game_test.py --drive-d DIR --game-own-clients   # no own-client stand-in (stop 2 fixed)

The system link test runs every copy on 127.0.0.1 with a base of its own
and the partner's base in `PORT_ONLINE_LINK_BASES`, so its broadcasts go
to 127.255.255.255 and nothing leaves the machine. Its join mode stands
in for three pieces of the port build that a join needs and discovery does
not: the network's memory stage (`function_81780`, the first entry of the
stage table), the message types address that
`network_stream_allocate` stores as retail's (0x528588), and the eight
slots a connection's own client is called with (`c_base_450d40` has three).
Each stand-in goes when its cause is fixed; a fourth, for five globals
retail keeps inside the network configuration, went when the game source
made them the configuration's fields. Output goes to
`build/port/online-system-link/system-link/`. The clang
modes need `port/probe.py`. The stand-ins need the system
services header (`port/platform/xtl.h`) for the base status codes. Add
`--host-headers` when the compiler layer reaches the host's C headers.
Output goes to `build/port/online-test/` (or `--tag`): the objects, the
test programs, `build.log`, and `defined.txt`, the generated list of the
names the game-side objects define (`native-defined.txt`: the native ones).

## Linking the port

`online_offline.cpp` is built as a game file. For the native families,
add `-DPORT_ONLINE_NATIVE` to every file here, build `online_native.cpp` as
a game file and `online_host.c` as host code, and link both. Leave the
`*_test.*` files out. `port/link.py` does all of this: it collects this
folder, and its `--online-native` turns the native families on.
