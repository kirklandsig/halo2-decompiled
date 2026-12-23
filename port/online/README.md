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
| `online_native.cpp` | Native networking, built only with `PORT_ONLINE_NATIVE`: start-up and the link, the title address, the socket calls, the secure network layer's keys, addresses and connections, the quality-of-service probes between machines, the online service's start-up and its probe (an answer that reached no one, round 249), the accounts and sign-in (round 247), and the voice engine (60 names with the console's socket set, 59 with the host's; 21 of them are the voice engine's), plus `port_voice_order_of`, the engine's counts of a talker's frame order for the tests. Built as a game file is built, so each definition has the game's declaration and decorated name. |
| `online_host.h` | The boundary between the two sides of the native code: plain C calls, with the convention written out, and structures with the same layout in both ABIs (an address, the header in front of each datagram, what a headset heard from a talker, and the engine's counts of a talker's frame order), the accounts setting and the datagram trace (round 247). |
| `online_host.c` | The host side: the same calls carried out on the host's sockets, the port's network settings (see below), the host's random source, the worse link a test can ask for, the online service trace (round 245), the accounts setting and the datagram trace (round 247), the error line for a port it cannot bind (round 249), the headset the voice engine talks and listens through (the scripted one, or the sound one below), and the speakers (round 250: each talker's frames of speech decoded and fed to the sound device's voice source, `port/sound/voice_source.h`, with the game's playback priority and mix bins for port 4 passed on; round 251: whether the game has a talker on there, and what the voice source still holds of it, for the tests). It has two parts: the shared part, the same on every host, and the host's part for a POSIX host. Built as host code (`RUNTIME_CC` in `build_test.py`). It is empty without `PORT_ONLINE_NATIVE`. |
| `online_host_system.h` | What the shared part of `online_host.c` asks of each host's part: the socket calls themselves, each thread's last failure, the interfaces, the process's number and a pause. |
| `online_host_windows.c` | The host's part for a Windows host (round 243), on the system's socket library, which it loads at run time and calls through pointers (see "On Windows" below). Empty on any other host and without `PORT_ONLINE_NATIVE`. |
| `voice_sound.h`, `voice_sound.c` | The sound headset: a microphone and an earpiece, each the host's own sound or a sound file, for `online_host.c`'s headset calls. The host's sound is four calls (`port_voice_device_open`, `_read`, `_write`, `_close`); this file has them for a POSIX host, on the sound server's client library. The two threads it starts for the host's sound ask the runtime for their stack for a fault's report first of all (`port_host_fault_stack`, round 263), so a program that links this file links the runtime's file with that call too. Host code, and empty without `PORT_ONLINE_NATIVE`. |
| `voice_sound_windows.c` | The same four calls for a Windows host (round 243): the system's wave devices, found at run time through the runtime's host layer (`port/runtime/host_wave.h`, round 253). Empty on any other host and without `PORT_ONLINE_NATIVE`. |
| `voice_codec.h`, `voice_codec.c` | The port's own speech codec for it: 20 ms of speech in the nine bytes a headset's frame holds. Host code, and empty without `PORT_ONLINE_NATIVE`. |
| `voice_speakers_test_stand_in.c` | The tests' stand-in for the sound device's voice source (round 250), for `build_test.py`'s two programs, which link the host side without the sound device: it records what the host side asks of the speakers, and has no mixer, so a talker holds what it was fed (round 251). Its name keeps it out of `port/link.py`'s image, which links the sound device itself. |
| `online_offline_test.cpp` | The offline test: calls every stand-in and checks the answers the game depends on, and the record of online service calls (below). It runs 158 checks with the console's socket set and 157 with the host's. With `PORT_ONLINE_NATIVE` it runs 103, checking that every family not yet native still answers offline. |
| `online_service_calls.h` | The online service stand-ins that record their calls, by address and name, for the tests that read the record. |
| `online_service_test.cpp`, `online_service_test.py` | The online service past start-up, through the game's own code: one copy of the whole game with the switch on starts up with its link up, makes every sign-in, presence and service call it makes after start-up, the way its screens and frame make them, and checks that each answer leaves it offline cleanly (66 checks). The script builds it with `system_link_test.py`'s steps and runs it. |
| `online_native_test.cpp`, `online_native_test_host.c`, `online_native_test_server.c` | The native test: 324 checks on the loopback interface, making the calls the way the game's callers do, including the accounts and sign-in (17, round 247), the online service's probe (4, round 249), a session's host and a client in two processes (with a port another socket holds: 5, round 249 and lane 15's round 256), the speakers (13, rounds 250 and 251), the system link broadcasts, and the voice engine driven as the game's voice code drives it (95 checks: the frames, their order when they come shuffled, voice mail as the voice message screen records and plays it, and the sound headset with sound files and with a sound server, whose two threads must have the runtime's stack for a fault's report: round 263) and the worse link (13), and what a stranger on the network can send (25, lane 15's round 249). The host file plays the far end of a TCP connection, which the game never does itself, sets the port's settings, makes and reads the sound files and starts the second process (a fork on a POSIX host; on Windows the program is started again, with what the client needs in its environment). The server file is a stand-in for the host's sound library, built as a library the test names: the sound server's client library on a POSIX host, the wave devices' on Windows. So the test never opens a real microphone. Since round 255 it also takes the sound device's output (any rate, one or two channels, and on Windows the output's pause and restart), so one copy of it can serve a whole game's sound output and headset at once (`system_link_game_test.py --host-sound`), and it numbers every stream it opens in one count for the process. On a POSIX host its stream calls run on the headset's own threads, so it can write what alternate signal stack such a thread has, and run one's stack out when a run asks for that (round 263). |
| `system_link_test.cpp`, `system_link_test_host.c`, `system_link_test.py` | The system link test: copies of the whole game (`port/link.py --online-native`) find each other on the loopback network through the game's own code, a host's session answering a client's system link search. In join mode the client then joins the session as the network squad browser does, with a stand-in for the one piece the port build lacks (the network's memory stage, named in the test and below), and checks that each stream names the message types by the object's address (round 250). The script links the game, builds the test in place of the port's start-up (its `build_program`, which the online service and game tests use too), and runs five copies, three at a time at most. With `PORT_ONLINE_TEST_JOIN_FRAME_MS` the join runs at a slower frame (round 247, "Why a join fails" below). With `--windows` the copies are Windows programs under Wine (its `build_windows_program`, which the other two tests use too), and with `--mixed` some are and some are not (see "The whole game as a Windows program"). `system_link_test_host.c` is the whole-game tests' host side (sleeping, the clock, files, and a fault report that names every code address on the stack, which the game test uses, with a fix-up of aligned SSE moves at addresses not on a 16-byte boundary: stop 10). It has a Windows part, where the fix-up is the runtime's own. |
| `system_link_game_test.cpp`, `system_link_game_test.py` | A system link game played through the game's own code, with the game's maps on each copy's `d:` drive (the user's own copy, read only): a host and one to three clients, each a copy of the whole game that runs the game's whole start-up and its main loop's pass without the drawing; one more copy loads the main menu as the game does first. In the map every copy walks its own player with a scripted gamepad; the host checks that every player walks on the ground, and each client that it has the players where the host has them and that the host has its own player's walk. The host then ends the game, takes the session back to the lobby and starts a second game. Each copy prints the steps it reaches and a `stop:` line where it stops (below), and counts the game's betrayal boot requests it sees in the map (round 250: none may come). With `--speak FILE --speakers` the last client has no headset, and its game must play the host's talk on its speakers, through the sound device (round 251). With `--host-sound` every copy's sound output and headset play through the host's own sound calls, one library serving both (round 255). With `--voice` every copy's walk keeps off drops, and the host's places for the voice turns keep 2 from the other players and out of the map's kill volumes (round 256). With `--actions 3` and `--actions 4` the host's places beside a vehicle and in front of one keep the same two rules, and a seat try gives each vehicle to one player for the whole try (round 257). The host also reports where the map's kill volumes stand against the vehicles; with `--kill-edge` it moves the fire's first vehicle to a kill volume's edge, so that the place rules must refuse places in the volume; a vehicle on its side or back is not used for the seat tries; and a copy's seat tries at a vehicle that no player got into in that seat window are set apart (rounds 258 and 260). The host puts a player for a seat try only at a place where the game's own seat-entry test would offer it a seat of that vehicle, and each copy prints what the game's own calls said of each try that got no seat (round 261). With the player's executable in `HALO2_PORT_XBE` the test runs on the game source as it is (round 252). The game source now answers stop 5 itself, so the script asks `port/link.py` for no stand-in (round 262). With `--host-sound` on a POSIX host the sound output's thread must have the runtime's stack for a fault's report, as the headset's two must (round 264). |
| `menu_run.py` | Copies of the whole game with the port's own start-up (`port/link.py`'s run image), driven through the game's menus on the loopback network (round 245; "The online service from the menus" below). Each copy follows a plan of presses made when it shows the screen a press is for: the runner reads the screens from the copy's memory (the window manager's screen objects, named by their classes' tables in the image) and tells `menu_pad.c` what to press. It keeps each copy's output with times, its frames as pictures, and a summary: the screens, the presses, the online service calls in order with the game functions that made them, the maps each copy's cache holds (round 246), and where the copy stopped. A run can start each copy with another run's map cache (`--root-from RUN/COPY --root-files GLOB`) and end once given cache slots hold finished copies (`--until-cached`). `--join-failures 1` stops a plan at its first failed join, and the plan `xbox-live-sign-in` signs a profile in with one of the port's accounts (round 247); `xbox-live-sign-in-cancel`, `-troubleshooter` and `-continue` answer what the game shows after it (round 248). The summary gives each copy's frame times, also over each join, and `--end-after-join` ends a run soon after its join (round 248). With `--windows` the copies are Windows programs under Wine, and with `--windows-copy NAME` only the named ones: their names come from the image's map file, and each ends itself, since the runner signals no Windows copy (round 263). The plans take the title's list of profiles as they find it: a new profile and its name on a new drive, the saved profile on a drive a run kept, so a run can start from another run's whole drives; `--profile kept` or `new` says which one a run is to have (round 264). The step reads the list from the copy's memory, its items, their profiles' names and the accounts they remember, and the focus, and moves the focus a checked tap at a time: `--profile-name NAME` takes a saved profile by its name on a drive with several (round 265). The list of accounts is read the same way and answered with a checked move ("Don't sign in", or the first account in the sign-in plans); a profile whose automatic sign-in ends in the network problems dialog is taken again after Cancel, since the game tries that sign-in once a run; and the summary reads each saved profile's remembered account from the game's profile files at the start and the end (round 266). The plans `system-link-host-game-end` and `system-link-join-game-end` take a system link game to its end: the host ends it from the pause screen (its list and the dialog that asks, read from the copy's memory and answered with checked moves), every copy shows the results, and the host's B there brings the lobby back; `--games N` plays N games one after another, `--review` opens the last game's results again from the lobby, `--pause-look` reads a joining copy's pause list, `--leave COPY` has a joining copy leave from the results, and `--quit COPY` has a copy quit the running game from its pause list (when it is the host, the copies that stay go on with the leader the session has then). The runner reads each copy's session owner state and the results' rows for the summary, and the profile step follows a list of profiles that scrolls (round 267). With `--fight` nobody opens a pause screen: each copy's player walks to the others and fights them on its gamepad (`menu_fight.py`) until the game ends by its own rules; `--quit host --games N` goes on after the host has quit with games the session's new leader starts from the lobby; and the runner reads from each copy's memory whether it leads its session (round 268). |
| `menu_fight.py` | The player `menu_run.py --fight` steers (round 268). It reads the players, their places and vitality, the view, the scores and the map's collision mesh from the copy's memory, works out where a player can stand and the way to the nearest enemy, and writes the pad file's `steer` lines: the sticks to walk and turn, the trigger, a melee blow, a jump. It writes nothing to a copy's memory and holds nothing of any map. |
| `menu_pad.c` | The gamepad for `menu_run.py`: with `PORT_ONLINE_MENU_PAD` naming a file, a thread plugs one gamepad in and makes each press a line added to the file asks for, through the runtime's backend calls: a hold of some seconds, or a tap that is down for exactly one of the game's reads of the gamepad (the menus repeat a dpad direction held 250 ms); a tap of up to four buttons in turn, each going down at the read the one before is let go (round 248: a move and a choice together). The line `end` makes the program end itself the way the host's Ctrl+C ends it, for a copy the runner must not signal (round 263). The line `steer` sets the whole gamepad at once, both sticks and any buttons, from the game's next read for a number of its reads, and the next one takes its place at once: for a player in a map (round 268). The thread asks the runtime for its stack for a fault's report first of all (round 263). Host code; without the variable it does nothing. |
| `online_windows_test.c` | What a real Windows PC does to this folder's host code and Wine does not show ("On Windows: the host side"): a program of its own, for Windows only. |
| `changing_network_test.py`, `changing_network_test.cpp`, `changing_network_test_host.c` | The native networking on a network that changes, and on one a stranger fills (lane 15's rounds 255 and 256): 13 parts, each in a private network of its own (Linux only) with made-up cards. Ten change the network: which card is taken, a private network's tunnel, a cable out, a network that comes late, another address, a card that is away for a moment or for longer, with and without a session. Three fill it: a flood of noise beside a player's datagrams, a socket that is never empty, and probes that ask for a session's data. About 20 seconds. |
| `headset_server_test.py`, `headset_server_test.c` | The headset while the host's sound server goes away and comes back: a sound server of its own, stopped and started again (Linux only, 6 seconds). |
| `network_away_test.py` | A system link game of two copies that lose their network again and again, in turn: `system_link_game_test.cpp`'s program, each copy in a private network of its own with the default port base, real broadcasts and the port's own choice of card. Nobody may be thrown out. |
| `stranger_test.py` | A stranger on the network against real copies of the game (`system_link_test.cpp`'s program): searches without end, noise, and damaged copies of the session's own datagrams from outside and in the members' own names. No copy may stop, and a join must get through the noise. |
| `build_test.py` | Builds the code and the tests: game files with `port/probe.py`'s command, host files with `RUNTIME_CC` (with SSE2 floating point since round 256, as the port's link builds them). It links them with the host's C library, runs the tests, and lists the names defined. With `--windows` it builds both tests as Windows programs instead, the way the port's Windows build builds this folder, and with `--wine` it runs them under Wine. With `--native` the programs link the runtime's file with the fault calls too, and the native test is run twice more, each time with one of the headset's threads made to run its stack out: the run must write the runtime's line for it and then end by the fault (round 263). |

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
  for a callback that the stand-in never makes. (The native engine,
  below, makes those callbacks.)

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
  the key it was last used under). It needs the key to be registered, and
  an address that can be one machine's (not a group's or everyone's).
  Turning a secure address back gives the peer's console address and key,
  whole, which is what the game needs to find a peer it has only received
  a packet from. Releasing the last registration of a key drops the peers
  used under no other. When all 40 places are taken, a new peer gets the
  place of one that only a datagram made, or else of one the game asked
  for that has been silent for a minute.
- **Datagrams.** Each one the port sends carries a short header in
  front: a marker, whether it went to a secure address, the sender's
  console address and, if so, the key. To a secure address it goes to the
  peer's host address; any other address is taken as it is. The far end
  drops a datagram without the header or with nothing after it, and a
  secure one whose key is not registered there or that does not come from
  its sender ("What a stranger on the network can send" below). For a
  secure one it makes (or finds) its own association for the sender and
  gives the game that secure address as the sender; for any other it
  gives the host address. The game's datagram ports are the host's less
  the base, at both ends. The game reads a socket until it is empty, or
  for 8 milliseconds without a pause (and at least 64 datagrams); then the
  socket reads as empty until the next frame.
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
  after 2 seconds, so a lookup always completes. An answer counts only
  with its lookup's number, which is random, and under the key it was
  asked under. Round trips count to the frame an answer is read in. The port measures no bandwidth: a result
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
  signed in (next section), except the accounts and sign-in below.
- **Accounts and sign-in** (round 247). With `PORT_ONLINE_ACCOUNTS` set,
  the account list call lists the machine's accounts, and the sign-in call with
  one of them starts a sign-in task that runs for 1 s and then fails as
  an attempt to reach a service that does not answer fails
  (the task step call, the sign-in result call, the task close call).
  Nobody is ever signed in. Without the setting every answer is the
  offline one ("Accounts and sign-in (round 247)" below).
- **Voice** (round 240). The engine keeps what the game tells it and
  makes the game's callbacks; the headset is the host side's. A setting
  names the controller ports that have a headset (below); without it
  every answer is the offline one, and the game is as silent as before.
  With it, the port's status is "inserted", so the game marks its
  player as one that can talk and tells the other machines, and each of
  them registers that player with its own engine as a remote talker.
  Each time the game runs the engine it gets the frames the headset has
  ready, 10 bytes each (the only size the game queues), at most 8 a
  port in one run. The game routes them, queues them and sends them
  with its own packets; the far end's game hands each one to its
  engine, which takes it for a registered talker and passes it to the
  headset. A talker counts as talking while its last frame is no more
  than a quarter of a second old, which is what the game's talker marks
  ask. Voice masks, mix bins and priorities are kept and not used yet.
  The processing modes are not told apart: the game's table of them
  (`g_52731c`) holds no values in a build from source, and the game
  itself drops the frames of a port that is off.
- **The voice frames' order** (round 241). The game copies the engine's
  10 bytes whole and sends nothing with them that counts, so the engine
  keeps the first byte for its own running number of the port's frames
  and the headset has the other nine. With three machines or more the
  game relays some members' frames through the host, and when everyone
  talks a few of a talker's frames come after later ones: measured on
  the scratch copy before the change, up to 7 numbers and 84 ms behind
  (one of the game's sends; it sends about 12 times a second). The far
  end's engine now plays a talker's frames in order. A frame that comes
  early waits, with room for 15 (a whole queue of the game's), until the
  ones before it have come or one of the waiting has waited 200 ms; then
  the missing numbers are given up. Frames that come in order never
  wait. A frame whose place has gone is dropped. The first frame, the
  first after half a second without one, and one 32 or more away from
  the expected number (the out-of-sync distance the game gives the
  engine, `dwOutOfSyncThreshold`, taken as a count of frames) begin a
  new run, since a talker's game sends a listener only the frames meant
  for it. Since round 242 the headset is told of each number given up,
  so a codec can go on from the frame before it, and the wait also ends
  when the headset has less than 60 ms of the talker's sound left to
  play: a lost packet then makes no pause in the talk.
- **Voice mail** (round 241), for the voice message screen
  (`unknown_2c8f36.cpp`; it is reached from an Xbox Live message, but its
  calls are the engine's alone). Recording takes the port's headset
  frames into the game's buffer (0x499a bytes) in place of chat, until
  it holds the 15 s the screen gives, the buffer is full, or the 15 s and
  a quarter of a second more have gone by (a headset gives frames only
  while someone talks), or until the screen's stop; then the engine
  writes the buffer as a RIFF file and tells the game the time in
  milliseconds and the size (`VoiceMailDataReady`). At
  a stop it tells it from within the stop call, since the game clears
  its flag itself and then plays the size it was given. The RIFF file
  is what the game checks before it plays or sends a message ("RIFF",
  "WAVE" and "fmt " at 0, 8 and 12, `voice_data_is_wave`, 0x53db0); its
  fmt chunk names the port's own format, one 9-byte headset frame for
  each 20 ms. Playing hands the frames to the host side one each 20 ms,
  on the port's headset or, when the game forces it for a port that
  cannot talk, on the speakers, and tells the game at the end
  (`VoiceMailStopped`). A message in any other format fails, as offline,
  so the game never marks the port as playing.
- **The scripted headset** is the voice's counterpart of the runtime's
  scripted gamepad. It captures no sound and plays none.
  While a port talks, a frame is due every 20 ms; its 9 bytes carry a
  marker with the port, a running number and a check word, so the far
  end counts how many arrived, how many numbers are missing between
  them, whether any came changed or out of order, and how far behind.
  Frames nobody asked for within four intervals are dropped, as a
  microphone's buffer would run over. A port's voice mail played is
  counted the same way, on an ear of its own beside the game's 16
  talkers, with the frames played on the speakers counted apart.
- **The sound headset** (round 242) is the one a player uses: a
  microphone and an earpiece behind the same calls (`port_voice_headset`,
  `port_voice_capture`, `port_voice_play`, `port_voice_play_mail` in
  `online_host.h`), each the host's own sound or a sound file (settings
  below). The host's sound is the sound server on a POSIX host and the
  wave devices on Windows. Nothing listens to a microphone unless its
  setting names the host's sound. The microphone sends frames only while somebody
  speaks, judged against the quiet of the room, with the 40 ms before a
  word and the 300 ms after it. The earpiece plays every talker at once.
  The game sends voice about 12 times a second, so a talker's frames come
  several at a time: each talker has a queue that starts to play with
  120 ms or more in it, takes more after it has run dry in the middle of
  a word, and leaves out quiet blocks when more than that waits.
- **The speech codec** (round 242; `voice_codec.c`) packs 160 samples, 20
  ms at 8,000 a second, into 72 bits: a ten-step predictor of the
  speech's spectrum (30 bits), and for each half the pitch period and its
  gain and five pulses and theirs. It is the port's own, made for the
  nine bytes the game's queue leaves, and no other program reads it, so
  every copy in a game needs this port. On recorded speech it keeps a
  segment signal to noise ratio of about 8 dB (9 before the decoder's
  last filter, which trades some of it for less hiss), and 6.7 dB with
  one frame in twenty lost. On a longer passage (round 243: 167 seconds,
  three synthetic voices reading a text and then the recorded clips) the
  loudness curve that the game test compares matches at 0.99 of 1, at
  0.97 with one frame in twenty lost and 0.95 with one in ten. The ratio
  there is 7.5 dB, and the decoded speech is 0.75 dB quieter. A frame
  costs 0.4 to 0.5 ms of one processor to code and 0.01 ms to decode on
  a busy machine, 2 to 2.5% of its 20 ms.

Everything else still answers offline: the online service past its
start-up (including the address of its servers and its own probe). With
the switch on and a host address, the game
starts its transport, and system link play between copies of the port
reaches the native code.

## What a stranger on the network can send

Every datagram comes from outside, and a session's key is announced to
the whole network, so any machine there can send datagrams that look like
a member's. Lane 15 read this folder with that in mind (its round 249).
The sizes and indexes in a datagram were already checked against what
they are used for, and none could write past a block. What a stranger
could do, and what stops it now:

| What could be sent | What it did | Now |
| --- | --- | --- |
| Datagrams under the session's key with 40 made-up senders | Took all 40 places for peers: nobody else could join or be heard until the key was released | A sender the game never asked for gives its place to the next one |
| A datagram with a member's console address, from another machine | The game took it as the member's | Dropped, unless the member has been silent for 2 seconds or its own address is the one it came from |
| A member's datagram under another registered key | The member moved to that key and was dropped with it | The member stays while any key it was used under is registered |
| This machine, a group address, everyone or 0.x.y.z as the sender | Got a place as a peer, and what the game sent that peer went to that address | Dropped, and no such address is a peer's |
| The port's header with nothing after it | Read as 0 bytes, which ends the game's look at that socket for the frame | Dropped, and the next one is read |
| Datagrams faster than the game reads them | The game's read loop did not end | A socket reads as empty for the rest of the frame after 8 ms of reading (lane 15's round 255; before it 2,048 datagrams at once and 2 a millisecond, for all sockets together: 5,000 datagrams a second of plain noise then hid every game and lost most of the players' own) |
| Many searches in one datagram (99 fit) | The host broadcast an answer to each: 10 times as many bytes for a session with nobody in it, more with players | At most 32 broadcasts at once and 20 a second (lane 15's round 255) |
| Probes for a session's data with a made-up sender | 18 times as many bytes went to the machine named | A machine gets the data 16 times at once and then 10 times a second, all together 256 and 250; past that the answer comes without it (lane 15's round 255) |
| Answers to a lookup's probes | Lookups were numbered from 1, so anyone could answer for a host | The number is random, and the key has to be the one asked under |
| Voice frames made for the purpose | The decoder's sound grew past every number, and that player was silent from then on | The decoder starts again |
| Voice frames faster than talk (about 46 fit in a datagram) | Each was decoded, up to seconds of work in a frame | A talker gets a frame for each 20 ms, with up to 512 saved up |

Four faults of the port's own came up beside these. Session identifiers
were drawn from a generator seeded with the clock's seconds and a fixed
address, so two copies started in the same second drew the same ones;
they now come from the host's random source. A wait cut short by a signal
started its whole time again. The worse link a test can ask for kept
datagrams without limit (4,096 now). A line of 255 or more characters
stopped the pad file's reading for good.

What is left open, by design of the port's datagrams: nothing in them is
signed or encrypted. So:

- Somebody who has a session's key can join the session, or spoil a
  join: a damaged copy of a joining machine's datagram, sent from any
  address of its own, reaches the game's own reader as that session's.
  Everybody on the network has the key of a system link session, since
  the game announces it with the session's description
  (`network_session_description.cpp`).
- A machine on the same network that can send from a member's own host
  address can still speak for that member, and so end the session.
- Anyone who can read the network's traffic can read the game's.
- A member of the game itself is trusted as far as the game trusts one.

None of these stops a copy of the game (`stranger_test.py`), and none is
to be closed here. Signing each datagram with the session's key would not
do it, since everybody has that key; it would take keys the two machines
agree on between themselves. Play with people on a network you trust.

The checks are the native test's group for strangers, and one or more in
each of the voice, worse link and two-process groups. Of the 34, 19 fail
on the code before that round; the others make sure that what should
still work does.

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

## The online service from the menus (round 245)

`menu_run.py` runs copies of the whole game as `port/link.py --run` does,
with the port's own start-up and the game's maps on `d:`, and drives each
one through the game's own screens. With `PORT_ONLINE_TRACE` set (the
runner sets it), every online service call the stand-ins record, the
native start-up and clean-up of the service, and the native key calls and
the turning of another console's address into a peer's (a game made or
joined: the key creation call, the key registration call, the key release call,
the address translation call) write a line on the
standard error: the call, the return addresses of the call and of the
three calls that led to it (the game's files keep a frame pointer in
every function), the call's count and the time (`port_net_trace`,
`online_host.h`). The runner names the addresses from the image's
symbols.

**The presses come from what each copy shows.** Fixed press times
(`--press`, the runtime's gamepad script) did not hold with two or three
copies at once: a copy that the host's load slows reaches a screen up to
60 s after another, and a press that comes too early is lost or lands on
the screen before. So the runner reads each copy's screens once a second
from its memory (it is the copies' parent, so it may read `/proc/PID/mem`):
every screen object the window manager (`g_54d598`) points at, named by
its class's table of virtual functions (`c_press_start_screen`,
`c_profile_mode_screen`, `c_virtual_keyboard_screen`,
`c_gamertag_select_screen`, `c_main_menu_screen`, `c_4way_signin_screen`,
`c_network_squad_browser_screen`, `c_session_lobby_screen` and the rest).
A plan step presses when its screen is there and the screens have not
changed for 8 s, and presses again after 30 s when nothing changed (a
screen can take no button for up to 90 s while three copies start
together). The main menu's choice reads the screen that follows to tell
which item was chosen, goes back with B and chooses again when it is
another one. `menu_pad.c` makes the presses. Plans: `system-link-host`,
`system-link-host-start` (the same, and the host starts the game 30 s
after the client has joined), `system-link-join` and `xbox-live`.

**Moves in a list are taps.** The menus take a dpad direction again once
it has been down 250 ms (`function_1907bf`: a direction counts on its
first frame down and on every frame from 250 ms on, at most once in
250 ms, `function_190a3d`). A copy draws a menu frame in one to two
seconds, so a hold of 0.8 s was two or three moves, and the main menu's
five items wrap round: runs m5 and m6 ended on split screen and Xbox Live
in place of system link, which looked like moves not taken. A tap
(`menu_pad.c`) is down for exactly one of the game's reads of the
gamepad, counted through the runtime's before-read call; from run m7 on
every main menu choice was right the first time (three taps, then A).

**What the game calls, in order** (runs m1 to m6 of round 245; every copy
with the link up on 127.0.0.1, `--online-native`; the online service
answers offline, "How the stand-ins answer" above). From the title to a
lobby the game makes three online service calls, and one more when the
main menu's Xbox Live item is chosen. No other online service call came
in any run: the main menu, the campaign options, the 4-way sign-in, the
lobby and the frames in between make none.

| # | When (first seen) | Call | From (the calls that led to it) | The answer and what the game does | What the port needs to go one screen further |
| --- | --- | --- | --- | --- | --- |
| 1 | 0.1 s, once | the online start-up call | `function_8d840` (the transport's start, 0x8d840) <- `function_8d690` <- `function_137c20` <- the main loop `function_12b690` | native: S_OK, the transport starts (the link is up) | nothing: it is native already |
| 2 | 9 to 15 s, at the title's start press, once | the accepted-invitation query | `online_get_accepted_game_invite` (0x6d210) <- `c_press_start_screen::handle_start` (0x22f3b5) <- `c_press_start_handler::invoke` | E_FAIL: no invitation, so the first user signs in with a profile: the choose profile screen | an invitation accepted outside the game in the last 15 minutes (S_OK, the inviting friend and the accept time) would ask whether to join that friend's game (dialog 0x7d) and then need the friends service of a signed-in user; offline there is none to give |
| 3 | 42 to 165 s, as the new profile is saved, once | the account list call | `online_get_users` (0x6c800) <- `c_gamertag_select_list::v1` (0x24af1a) <- `c_class_1a2c81::v1` <- `c_screen_with_menu::v18` | S_OK, 0 accounts: the "sign in to Xbox Live" screen lists "Don't Sign In" and a dimmed "Register New Account"; A on the first goes to the main menu | at least one account (the account record: a valid xuid, the gamertag at +0xc, the passcode option): the list shows it, and A on it signs the profile in with it (`s_player_slot_profile::sign_in`, 0x24b664), which reaches call 5 |
| 4 | when the main menu's Xbox Live item is chosen (run m3), call 2 | the account list call | the same chain | the same screen again (`main_menu_list_choose_xbox_live`, 0x2308e0: the link is up and the slot has a profile) | the same |
| 5 | not reached in a menu run | the sign-in call | `function_6c8b0` <- `s_player_slot_profile::sign_in_live` (0x24b824) | (online_service_test.py drives it: E_FAIL and no task, the profile's "sign-in failed" path) | a task handle and S_OK; then the online task screen polls the task (the task step call until it is done, the sign-in result call, `online_task_get_logon_status` 0x6cd50) and reads the signed-in users query (each user's result and services); only then does the Xbox Live menu follow, with presence, friends and messages behind the sign-in test |

So the first online service screen a menu run reaches is the gamertag
list, and it is empty because the port has no account to give. The next
step is an account record and a sign-in task that completes: the native
family for accounts and sign-in, with no service behind it. Round 247
adds both ("Accounts and sign-in (round 247)" below); calls 3 to 5 then
answer natively when the port has accounts.

**System link from the menus.** With the link up, the main menu's
system link item opens the 4-way sign-in screen (mode 2,
`function_252433`), and A there opens the network squad browser
(`function_253185`), whose first item creates a game and whose other
items are the games the system link search found. The main menu's split
screen item opens the same 4-way screen (mode 1), but A there opens a
split screen lobby at once (runs m5 and m6, before the taps). Runs m7 to
m11 of round 245 (two copies, host and client, the link up on
127.0.0.1):

| Run | What the copies did | Where it stopped |
| --- | --- | --- |
| m7 | the host made a game (A on "Create New Game"): "System Link: Custom Game" pregame lobby, its profile alone in the party; the client's browser listed it ("Pregame (open)") and a tap moved onto it, but A came 6 s later, on "Create New Game": the client made a game of its own | the browser's focus went back to the first item (below) |
| m8 | the tap and A together: the client joined (the key registration call with the host's key, the address translation call with the host's address, no key made); the host made the client's address (`network_observer_channel_find_address`) | the client, 3 s into the join: a fault in `function_095580` (the unreliable stream's send) from `link_connection_send_acknowledge` <- `link_connection_establish` <- `function_0785d0` <- the gateway's `read_packet` <- `network_link_receive`: the stream's message types are at retail's address 0x528588, where the port has nothing |
| m9 | the same with `--stand-in-stream-types` (the runner puts the port's `g_528000.collection` in place of that address, the stand-in `system_link_test.cpp` makes): **both copies in one pregame lobby**, "2 player(s) in party"; the client shows "Halo0001 is the party leader" and "Waiting for Halo0001 to start the game" | no stop (the plans ended at 305 s) |
| m10 | the same, and the host started the game: both copies "Waiting for everyone to load the map...", the countdown cancellable (X) | still waiting at 487 s, no fault (the host's plan gave up on a screen change and the run ended) |
| m11 | the same, with the cache copy's state read from each copy (`--watch g_55b4f0+0x800:0x20`) | see below |

The stop of a join from the menus is the stream's message types:
`network_stream_allocate` (0x82150, `src/link_connection.cpp`) stores
retail's address, 0x528588, in every unreliable stream it hands out, and
the first message on a link connection's stream, the acknowledgement of
the host's answer, reads the message types from there. It is the game
source's (the game-build lanes'); `system_link_test.cpp` stood in for it,
and so did `menu_run.py --stand-in-stream-types` for a measurement, until
batch 666 fixed the game source (round 250 took the stand-ins out).

The browser's focus: the browser refills its list on every update
(`function_252ed8`) and, whenever the number of games found changed,
puts the focus back on the item it was on, which a refill that dropped a
game cannot do, so the focus goes to "Create New Game". The system link
search (`function_b2ea0`) asks every 1.5 s and drops a game it has not
heard from for 2 s; at one to two seconds a frame the host's answer is
sometimes more than 2 s old when the client reads it, so the host's game
leaves the list for an update and comes back. On a console's frame rate
the answers come in milliseconds and the game stays. The runner's join
step makes the move and the choice together and checks the trace for a
key made (the key creation call: a game of its own), and then goes back and
joins again.

The map load: from the title on, the game copies the maps a game needs
into the cache drive (`map_load_request_update` every frame,
`map_copy_request`, the copy's states in `function_2141f0`, one step a
frame once the step before is done). In m11 each copy copied the main
menu's map (map F) and, from 4 s on, the map every multiplayer map draws
on (map G, 175 MB), 1 MB at a time (priority 5) at about 0.2 MB/s, one
chunk every two frames, and then map H (429 MB). The lobby's "load the
map" waits for both and then for the game's own map: the order is
retail's (round 246, next section). Each step of the copy is done
when the frame after it finds the task done, so the copy goes at the
frame rate of the software pixel stage (port/graphics, lane 4).

## The map cache before a system link game (round 246)

Round 245 left a question: why is map H copied ahead of the lobby's
map once a system link game is started? Read from the game's matched
code, and measured in run s1 below, the answer is that this order is
retail's. Map H is not asked for when the game starts. It is asked for
from the title on, at a priority the lobby's map never reaches.

**Who asks for which map, and at what priority.** One map copies and one
map waits (`g_55b4f0.requests[0]` and `[1]`, `include/cache_copy_globals.h`).
Each slot of the cache holds one kind of map (`cache_file_choose_slot`
0x214b80): maps G and H, which other maps draw on, in slots 0 and 1 (on `z:`), the main menu's
in 2, a multiplayer map in 3 and the campaign's in 4 and 5 (on `n:`,
`cache_file_path_from_slot` 0x214cc0).

| Priority | Map | Asked for by | When |
| --- | --- | --- | --- |
| 6 | map F, the main menu's (`g_468804`) | `map_load_request_get` (0x163680), every frame | its slot is empty |
| 5 | map G (`g_4687fc`) | the same | after F |
| 4 | map I, the campaign's first level (`g_468808`) | the same | only when `function_1910d9` gives 1 (the next campaign level of the first signed-in profile, or else the global preferences' one, 1 when that is NONE); while a session is in states 3 to 8 with a map (`get_values_4d08`), the request drops to 0 instead |
| 3 | map H (`g_468800`) | the same | whenever its slot is empty, in every state and with or without a session |
| 2 | the lobby's map | `function_18f100` -> `function_163890(map, 2)` | when the game starts; it waits there until the map is in the cache |
| 1 | the lobby's map | `function_065340` -> `function_163890(map, 1)` | every frame of a session in states 3 to 8 whose map is not in the cache |
| 0 | the profile's next campaign level (`function_191117`) | `map_load_request_get` | after H, on the main menu with no movie playing |

**The rules of the queue** (`map_copy_request` 0x213d20). A map takes
the waiting place only if the place is empty or its priority is at
least the waiting map's. A waiting map stops the copy under way
(`cache_copy_hurry` 0x214990) only if its priority is at least that
copy's. So:

- From the title, while map G copies (5), map H (3) takes the waiting
  place and keeps it.
- Once a lobby is live, the lobby's map asks at 1 every frame. Its
  priority is lower than H's 3, so it never takes the waiting place.
- When G is done, H starts. The lobby's map then waits behind it, and
  at 1 (2 after the start) it cannot stop H's copy.

The session test that round 245 suspected moves only map I. Retail's
default preferences (`global_preferences_set_defaults` 0x121220) leave
the campaign value at 0, so with a new profile `function_1910d9` gives
0, and map I is never asked for. Every one of these functions matches
retail, so a console makes the same requests in the same order. Only
the pace differs. In the port every step of the copy waits for a frame
of the software pixel stage. So from a new drive, the maps a system
link game needs took 32 minutes (run s1).
(`function_065340` runs from `network_session_interface_update`
0x63d80, which `function_8df50` calls on every pass of the main loop and
of the loading screen's wait.)

**Measured: run s1.** One copy, a new drive folder, the plan
`system-link-host` (the copy makes a system link game and stays in its
lobby). The runner watched the copy's two requests (`--watch` on
`g_55b4f0+0x934`, `+0xa34`, `+0xa38`, `+0xb38`) and ended the run with
`--until-cached 0,1,2,3`.

| Time | Copying (priority) | Waiting (priority) |
| --- | --- | --- |
| 1 s | map F (6) | map G (5) |
| 5 s | map G (5) | map H (3); it keeps the place through the title, the profile, the main menu and the lobby (from 414 s on) |
| 673 s | map H (3), G done at 668 s | map J, the lobby's map (1) |
| 1810 s | map J (1), H done at 1802 s | none |
| 1944 s | J done: the run ends | |

Map I was never asked for. The copy went at 0.1 to 0.5 MB/s, one step a
frame, with the frames 2 to 5 s apart on a machine whose load was 70 to
100.

**From the menus into the game.** In runs g1 to g5, two copies (host
`system-link-host-start`, client `system-link-join`,
`--stand-in-stream-types`, `--taps`) each started from s1's cache.

| Run | Drives and image | What happened | Stop |
| --- | --- | --- | --- |
| g1 | the four slots only | at start-up the game deleted every slot (no preferences, so `function_2136c0`'s language and build test failed) and began copying from nothing; the runner was ended at 204 s (the client had joined at 169 s) | none (ended) |
| g2 | the four slots and `z/preferences.dat` | all four maps in the cache from 1 s; the host's lobby was up at 148 s, the client joined at 197 s, and the host started the game at 229 s; both copies loaded map J (the scenario's type 1 at 250 s): **the first system link game reached from the title** | both copies at 250 s, on the first game tick: stop 5 (`function_31c100+0x80` writes through `g_484b38`, which is null) |
| g3 | the same, with the image linked by `port/link.py --stand-in g_484b38` | the same, into map J at 246 s | both copies on the first tick: stop 6 (item 6 under "A system link game, as far as it goes") |
| g4 | the same, on a scratch copy of the tree with stops 5 and 6 answered (not on main) | the client's join failed: it gave up the host's key 13 s after registering it, though the host had made the client's address, and the main menu came back with a message whose box drew no text; the plan waited, so the runner was ended at 244 s | none (ended) |
| g5 | g4 again, with the runner's failed-join step | the client joined on the first try (191 s); the host started the game at 223 s; both copies were in map J from 240 s to the plans' end at 528 s, and the game time advanced the whole way (1136 ticks on the host, 998 on the client, about 4 a second at this frame rate); the frames show the map and the score | none: both still going at the end |

Stops 5 and 6 are the game source's ("A system link game, as far as it
goes" below: the solver's scratch area and its start-up values). Nothing
of port/online's stops the menu path now. The join still needs the
message types stand-in (the game source's `link_connection` address).

## Accounts and sign-in (round 247)

`PORT_ONLINE_ACCOUNTS` (Settings below) gives the machine its accounts:
gamertags separated by commas. With accounts, `online_native.cpp`
answers the five calls of a sign-in to the online service natively. No
service stands behind them:

- the account list call (`online_get_users`, 0x6c800, from the gamertag list)
  gives the accounts. Each user record has its gamertag at +0xc and an
  id made from a hash of the gamertag, so the id is never 0 (`xuid_valid`
  takes it) and stays the same from run to run. A record has no guest
  number and no options, so the game asks for no pass code, and it has
  S_OK at +0x6c.
- the sign-in call (`function_6c8b0`, from `s_player_slot_profile::sign_in_live`)
  gives S_OK and a sign-in task when one of its four users is one of
  the machine's accounts. The game keeps the task as `g_467214`. For any
  other user it gives the offline answer: a failure and no task.
- the task step call and the sign-in result call run every frame
  (`function_6b4a0` -> `function_6c560` -> `function_6c2a0`). For 1 s
  after the logon they give "still running", status 0. After that they
  give the "cannot reach the service" status, status 4:
  `function_6c2a0` marks the task failed, and the online task screen's
  callback (`function_24b869`) runs `sign_in_failed`. Status 1
  (connected) is never given, so everything behind
  `online_logon_connected()` stays as it is offline.
- the task close call frees the task.

Without the setting every answer is the offline one, as before. The
offline test's 104 checks of a native build and `online_service_test.py`'s
66 still pass. The native test checks the family with 17 checks:
the list (names that read whole and names that do not), a logon with
an account and with an unknown user, and the task running, ending
after 1.1 s, and closing.

**Menu runs** (one copy, `--env PORT_ONLINE_ACCOUNTS=PortPlayer`,
`--taps`; plan `xbox-live-sign-in` from L3 on: the main menu's Xbox Live
item, then a move onto the account and A):

| Run | What happened | Stop |
| --- | --- | --- |
| L1 | plan `xbox-live`: the "sign in to Xbox Live" list showed "Don't Sign In", the account and "Register New Account"; the plan took the first item | none: back on the main menu |
| L3 | the sign-in call gave a task at 152.6 s | in the same frame: a fault in `function_1e6bd0+0xdf` (from `function_14d8b0+0x704` <- `game_loop_tick`), reading +0x6c5 through `g_51e9c0`, which was null |
| L4 | the same, with `g_51e9c0` watched: set from 1 s on and unchanged until the sign-in frame; the task at 149.0 s | the same fault |
| L5 | the same: the task at 135.5 s, and in that frame the task screen, the logon status (8 reads) and the first task step call | the same fault |

**Why it faults: the presence cache has no tail.** While a sign-in task
has status 0 or 1, the online tasks' frame (`function_6b4a0`,
`src/online_tasks.cpp`) also updates the presence name cache:
`function_8bf70((s_presence_name_cache *)g_4771c8)` (0x8bf70,
`src/online_presence.cpp`). The cache is 150 entries of 0x40 bytes
(0x2580 bytes), then a task index (+0x2580) and a pointer to the entry
being looked up (+0x2584). The source declares the entries alone
(`byte g_4771c8[0x2580]`) and the task index as a separate global
(`long g_479748 = NONE`). In retail they are one object: 0x4771c8 + 0x2580
is 0x479748, and the pointer is at 0x47974c. In the port image the
linker puts other globals after `g_4771c8`. The cache's task index is
then `g_50944e` and `g_50944f` (with two bytes after them), which hold
0, not NONE. The cache's pointer is `g_51e9c0`, the local players'
request states (`src/player_request_state.cpp`). So on the cache's first
update it polls task 0, which is no task (status 5). On that failing
path it writes an empty name, a team, a time and state 3 into the first
local player's request state as though that were the pending entry. It
then sets the pointer to 0, which nulls `g_51e9c0`, and the task index
to NONE. The image's code shows these reads and writes at +0x2580 and
+0x2584 of `g_4771c8`. The next player update reads through the null
pointer. Offline this never runs, because there is never a sign-in task.

This is the game source's to fix (the game-build lanes'): the cache
needs its two words right after the entries, as retail has them, so
`g_479748` becomes the cache's own task index. The runner cannot stand
in for it by writing the two words: `function_6c8b0` clears `g_50944f`
(the user-has-a-message flag) as it signs in, so the word stops reading
as NONE in the very frame that matters. Until the fix lands, a menu
sign-in with an account ends in this fault. The native family itself
is checked by the native test.

## Why a join fails (round 247)

In round 246's run g4 the client gave up the host's key 13 s after it
registered it. Round 247 found the cause: the client itself left the
join. The client's trace shows the key release call from
`network_session_release_key` <- `network_session_close` <-
`network_session_handle_join_abort_reply`. The joining session (session
1 of `g_510574`'s three) went to state 2 (the join aborted) on one of the
game's own join time limits. These are retail's logic, in matched code:

- The channel to the host must connect within 8000 ms of the join's
  start (the network configuration's `value1458`).
- The membership must arrive within 8000 ms of the connect
  (`value145c`). Until it arrives the client asks again every 1000 ms
  (`value1454`).

The limits count the clock (GetTickCount), not frames. The host answers
a join request in its own frame, and the membership comes about three
host frames after the channel connects. So a join fails once a frame
takes more than about 2.7 s. In g4 the frames were 2 to 3 s apart: the
machine's load was near 100, and the pixel stage draws in software.

**The join at slower frames.** With `PORT_ONLINE_TEST_JOIN_FRAME_MS`,
`system_link_test.cpp` runs both the host's frame and the joining
client's at that period from the join's start. The client prints each
change of its three sessions (the state, the time the channel
connected, the requests, the members). The time limit is max(10 s, 30
frames).

| Frame period | Channel connected | Membership | Result |
| --- | --- | --- | --- |
| 16 ms (the default) | 17 ms | frame 5 (66 ms) | joined after 99 ms, 6 frames |
| 1000 ms | 1005 ms | 4009 ms | joined after 6009 ms |
| 1500 ms | 1509 ms | 6011 ms | joined after 9011 ms |
| 2000 ms | | 8004 ms | joined after 12005 ms |
| 2500 ms | | 10003 ms | joined after 15003 ms; the host had 2 members from 5012 ms |
| 2800 ms | | none | failed (result 16) after 14007 ms; the host had 2 members from 5601 ms and 1 again at 14002 ms |
| 3000 ms | 3005 ms | none by 12012 ms | failed: state 2 at 12012 ms, state 0 at 15015 ms, result 16 after 18016 ms; the host had 2 members from 6003 ms and 1 at 18007 ms |

At 3000 ms the test's check "the join succeeds" fails, and 15 of the
test's 19 checks pass.

**From the menus** (round 247, two copies, `--join-failures 1`, the
joining session watched). Run j2 joined on its second try (the first
press made no join). Its joining session started at 252.5 s, and the
channel connected 1.7 s later. Requests went out at 254.2, 256.9 and
259.8 s. The membership came between 260.9 and 262.9 s (frames 2 to 3 s
apart): 6.5 to 8.5 s after the connect, against the 8 s limit. So the
menu joins of rounds 246 and 247 run at the edge of the limit, and the
g4 failure is that edge. Run j1 made a game of its own on its first two
tries (the browser had dropped the host's game, round 245's item), and
the run ended during the third.

Run g6 (the same two plans, both copies started from the seed's cache)
failed its join as g4 did. The client registered the host's key at
210.8 s, and the channel connected at 212.3 s. The client then read the
host's answers once a client frame, about 3 s apart (212.3, 215.3, 218.3
and 221.1 s), and sent its request again each time. The host answered in
its own next frame each time, 1.6 to 1.9 s apart. The 8 s limit passed
at 220.3 s, and the client's frame at 221.1 s found the membership not
yet come: state 2. The host's reply to the abort released the key at
224.0 s, 13.2 s after it was registered (`network_session_release_key`
<- `network_session_close` <- `network_session_handle_join_abort_reply`
<- `function_094220`). The main menu came back with a message, and the
plan stopped (`--join-failures 1`). Neither copy dropped a datagram.

So the cause is the port's frame time, not its networking. A copy that
draws a frame in under about 2.5 s joins. The port's frame time is the
graphics lanes' work. Until it improves, the runner tries a failed join
again (five times by default). With `--join-failures 1` the first failed
join stops the plan, so the failure stays visible.

**The datagram trace.** With `PORT_ONLINE_TRACE_PACKETS` set, every
datagram the port sends or reads writes a line on the standard error:
the socket, the header's kind, the length, the far address and port,
the first 16 bytes (8 before round 248) and the time. So does every datagram the native layer
drops, with the reason: no port header, a key not registered here, no
room for the sender, a kind the call does not take, nothing after the
header, or a sender it cannot come from (`online_host.h`).
In runs j2 and g6 the trace on both copies shows no drop. In both, the
client's first secure datagram (the join request, 88 bytes) went out at
the connect. What delayed each answer was the frames at the two ends,
not the network: in g6 the host answered 11 ms after the request
reached it, and the client read the answer at its next frame, 2.9 s later.

## Sign-in past the presence cache (round 248)

The presence cache fault (round 247, above) is the game source's to fix.
To see what comes after it, round 248 ran the sign-in plans on a scratch
copy of the tree outside the repository, with the cache given its two
words (`g_4771c8` 0x2588 bytes, `g_479748` the word at +0x2580) and no
other change to the game. Later runs added scratch answers in the port's
own files to go further: answers no service gives here, so none of them
is in the repository. Each run is one copy (`--env
PORT_ONLINE_ACCOUNTS=PortPlayer --taps`), its frames 3 to 5 s apart.

| Run | Scratch answers | What happened | Stop |
| --- | --- | --- | --- |
| S1 | the cache only | the sign-in call gave its task; 1 s later status 4 (the service cannot be reached); `g_51e9c0` stayed set, the cache's task index stayed NONE | the network problems dialog of `sign_in_failed` ("We cannot connect to Xbox Live. Would you like to start the troubleshooter?", Start Troubleshooter and Cancel, focus on Cancel); no fault |
| S2 | the same; plan `xbox-live-sign-in-cancel` | A on Cancel | back to the title screen; no fault |
| S3 | the same; plan `xbox-live-sign-in-troubleshooter` | up, A on Start Troubleshooter: the task closed, then `function_2238f4` called the dashboard launch call with no image | the program's own end (status 0): the port's runtime ends the program at that call (`port/runtime/console.c`) |
| S4 | + the task ends in status 1 (connected), the logged-on users call gives the account | `function_6c2a0` -> `function_6bff0` asked the service information call about the 13 services of `g_467178`, 12 of them required; the offline answer failed it, result 10 | a choice dialog with Start Troubleshooter and Cancel but no title and no text |
| S5 | + the service information call answers S_OK | in the same frame: the mute list start-up and read, the notification state call, the friends start-up, the new content check and the storage path call (twice); then the overlay screen the window channel shows while signed in (`c_screen_45bcd0`, `function_23586f`) | "Signing into Xbox Live, please wait..." for the 150 s left; no fault |
| S6 | + the service probe call answers a finished probe of one contacted target | the calls of S5, then (12 s later) the NAT type call (`function_2bb0e9` <- `function_2bb04e`), `task_succeeded` with the logged-on users, the team list call for the user (`function_abc70` <- `function_190728`), the notification read call (the window channel, each frame) and the stats write call (`online_stats_write` <- `function_074aa0`); then `c_progress_screen`, `c_4way_signin_screen`, the task screen and the main menu gone, the voice check (`voice_port_can_talk`) reading the logged-on users | the profile screen ("Choose Profile"): the profile with the account's gamertag, "Press A to continue", Y for friends; no fault |
| S7 | the same as S6; plan `xbox-live-sign-in-continue` (A on the profile screen) | the sign-in as in S6, then A: `c_xbox_live_menu_screen`; the profile screen gone; no new kind of online call after the sign-in's | the Xbox Live menu (Quickmatch, Optimatch, Create Party, Content Download; the news panel empty) for the 120 s left; no fault |

**Why S5 waits.** Each frame the task screen's callback
(`function_24b869`) asks `function_2bb04e` whether the task is still
running. With status 1 that starts the service probe
(`qos_service_lookup`, 0x7b5e0) and reports "running" until the probe
has no target pending (`qos_is_complete`). The port answers the service
probe call with a failure (`online_offline.cpp`: no service to probe), so
the probe's handle stays NONE and the next frame starts it again. The
dialog never closes; the game does not give up on its own. (Round 249
changed the native answer to a probe that reached no one, which ends
this wait: "The service probe's answer" below.)

So with the cache fixed, a menu sign-in with one of the port's accounts
ends at the network problems dialog, and both of its answers work (back
to the title, or the program's end). Getting further takes answers from
an online service: the connected status, the service information and
the service probe (S4 to S6). With those three answered (scratch only),
the sign-in goes through to the profile screen and, with A, to the Xbox
Live menu (S7), with no fault on the way.

## How often a menu join succeeds, and the frame times (round 248)

Round 247 found that a menu join fails once frames take more than about
2.5 s. Round 248 counted joins with the frame times measured. The runner
reads each copy's count of the game's gamepad reads (`menu_pad_reads`,
one a frame) every second, and the summary gives each copy's frame time
over the run, each minute, and over each join (from the join's press to
its result) for both copies. Every run is two copies from the title
(`--copy host=system-link-host --copy client=system-link-join
--stand-in-stream-types --taps --join-failures 1 --end-after-join 20`),
with the joining session's state and its join data (`g_510574` +0xecd4
and +0xeec0) watched. Runs J were linked with the port's C files at the
default optimisation, runs K and P with `--port-opt 3`; runs P also use
the two-button tap below, and runs Q the same with the 16-byte
datagram trace. The machine's load from other work was 77 to 152
throughout; no run had the machine to itself.

| Run | Load | Join presses | Result | Frame time over the join, client / host (s) | Channel connected after the start | Membership after the connect |
| --- | --- | --- | --- | --- | --- | --- |
| J1 | 77-89 | 1 | joined | 2.83 / 2.68 | 2.6 s | about 7.7 s, at the limit |
| J2 | about 100 | 2 (the first changed nothing) | failed | about 3.5 between requests | 1.9 s | none in 8 s |
| K1 | about 100 | 2 (the first changed nothing) | failed | 2.80 / 2.06 | | none in 8 s |
| K2 | 99 to 80 | 1 | joined | 1.60 / 1.40 | 1.5 s | 7.2 to 8.0 s |
| K3 | about 80 | 3 (two changed nothing) | joined | 1.78 / 1.70 | 1.7 s | 5.1 to 8.2 s |
| K4 | 80 to 137 | 3 (two made a game of its own) | joined | 2.04 / 2.16 | 1.7 s | 5.6 to 8.6 s |
| K5 | 137 to 95 | 1 | joined | 1.94 / 1.67 | 1.85 s | 6.5 to 8.0 s |
| K6 | 95 to 108 | 1 | failed | 2.42 / 2.26 | 1.7 s | none in 8 s |
| P1 | 109 to 139 | 1 | joined | 2.05 / 1.73 | 1.76 s | 8.6 s, read in the client's first frame past 8 s |
| P2 | 109 to 131 | 1 | failed | 3.24 / 2.34 | 2.2 s | none |
| P3 | 103 to 131 | 1 | failed | 2.68 / 2.05 | 1.75 s | none |
| P4 | 103 to 122 | 1 | failed | 3.00 / 2.17 | 1.95 s | none |
| P5 | 104 to 152 | 1 | failed | 3.52 / 2.64 | 1.96 s | none |
| P6 | 125 to 152 | 2 (the first made a game of its own) | failed | 3.64 / 2.67 | 2.55 s | none |
| P7 | 111 to 140 | 3 (the first changed nothing, the second made a game of its own) | joined | 1.99 / 1.78 | 1.74 s | 7.6 s |
| P8 | 111 to 131 | 1 | failed | 2.99 / 1.94 | 2.0 s | none |
| Q1 | 115 to 128 | 2 (the first made a game of its own) | failed | 2.83 / 2.13 | | none |
| Q2 | 115 to 142 | 1 | failed | 3.42 / 1.96 | | none |

For J and K the membership time is a range: from the last look that
found the session still joining to the first that found it joined. For
P it is when the client read the membership, from the datagram trace.

**What the counts say.** Eighteen joins were made in all (a press that
changed nothing or made a game of its own is not a join). With the
client's frames under 2.5 s over the join, 6 of 7 joined (1.6 to 2.05 s
joined; 2.42 s failed). At 2.5 s or more, 1 of 11 joined (2.83 s; 2.68
to 3.64 s failed). The P and Q runs had the busiest machine of the round
(load 103 to 152; Q1 also ran beside the round's last probe and tests),
and 2 of their 10 joins succeeded, both at about 2.0 s. In almost every
run the client's frames over the join were slower than the host's (the host waits in its lobby, the client has just left the
browser). So the answer to "how often at under 2.5 s" is: nearly always
at 2 s or less, not reliably above it.

**Where the time goes: the channel's own limits.** With
`PORT_ONLINE_TRACE_PACKETS` on both copies (runs P), the join is the same
exchange every time, and each step waits for the receiving copy's next
frame. The first byte of a session datagram is a set bit and then the
message type's index in `include/network_message_types.h` (0x11 the join
request, 8; 0x09 type 4; 0x0f type 7, the connection's close; 0x13 the
join abort; 0x31 the time synchronisation):

1. the client's join request (88 bytes);
2. the host answers with a connection request (9 bytes): it opens a
   channel to the client;
3. the client opens the channel on the other socket (26 bytes) and asks
   again;
4. the host answers on the channel (26 bytes, then 10 in its next frame,
   or not);
5. the client acknowledges (10 bytes) and asks a third time;
6. the host sends the membership on the channel (about 400 bytes, then
   90): joined.

Two of the game's own limits decide it, both 2000 or 6000 ms from the
network configuration's defaults (`src/unknown_0662e0.cpp`):
- **2 s for the channel.** The host gives up its connection request
  when 2 s have passed at one of its frames and the client's step 3 has
  not reached it (the connection settings' 2000 ms to connect,
  `link_connection_update_handshake`; no message to the client). The
  host answered when step 3 reached it 1.8 to 2.4 s after step 2 (P1,
  P2, P4, P5, P7), or 4.0 s after when its frame in between came 1.9 s
  after step 2 (P8); it did not answer at 4.0 and 5.1 s (P3, P6, and Q1
  at 3.6 s). The host then answers the client's next request with a
  session disband (0x1b, type 13, 8 bytes: the session's id), and the
  client's join ends (P6, Q1); in P3 the client's own abort came first.
- **6 s for the joining machine.** The host adds the client as a member
  at its first request. When a later request comes from a member whose
  properties have not come and 6000 ms (`value1468`) have passed since
  that first request, the host's join code (`function_5c720`) removes
  the member and closes its channel. Step 5 reached the host 6.7 to 7.8
  s after the first request in P2, P4, P5, P8 and Q2: the host sent a
  close (0x0f, type 7, 12 bytes) instead of the membership, and the
  client's join ended. At 3.9 and 5.6 s (P7, P1) the membership came.
  The close's reason (its last bits, shown since round 248's 16-byte
  trace, Q2) reads 17, the observer's channel close
  (`network_observer_close_channel`, the one `function_5c720` calls),
  and the client's close in answer reads 10 (closed at the other end's
  request), with the close's fields taken from bit 25. Q1 and Q2 are
  P's setup on an image with the 16-byte trace.

So the join needs four one-way steps (2 to 5), each up to a frame of
the copy that receives it, inside 6 s from the first request, and the
first two inside about 2 s. That is about two frames of each copy in 6
s, which fits the counts: about 2 s a frame joins, 2.7 s and more does
not. The client's own 8 s limit (round 247, `value145c`) comes after
these.

**Presses that changed nothing.** In runs J2, K1, K3 and K4 a join
press made no join (the game stayed in the browser) or made a game of
its own. The frames show the browser's details pane lit for the found
game right after each dpad-down, and back on "Create New Game" by the
next frame: the browser took its focus back to the first item between
the move and the A (round 245's item, `function_252ed8` when the number
of games found changes). With two taps the A came three or four reads
after the move. `menu_pad.c` now takes a tap of up to four buttons in
turn, each going down at the read the one before is let go, and the
join step writes `tap dpad-down a-button`, so the A comes at the read
after the move's. In the P runs every press made a join or met a
browser that had just dropped the host's game (P6's first, P7's first
two: the frames show the list without the game right after the press,
round 245's `function_b2ea0` item): no press was lost to the focus.

## The service probe's answer, joins with the stream types fixed, and ports that are taken (round 249)

### The service probe call

The online service's probe has one caller in the game,
`qos_service_lookup` (0x7b5e0), and that has one, `function_2bb04e`
(0x2bb04e), which the sign-in screen's callback (`function_24b869`)
calls every frame. While the sign-in task's status is 1 (connected) and
the probe's handle (`g_475338`) is NONE, it starts the probe and reports
"running"; once there is a handle it reports "running" until the probe
has no target pending, then `function_2bb0e9` passes the first target's
measurement on (only if the target was contacted) and releases the
probe. The call's result is tested only for 0. So a failed call leaves
the handle at NONE and the next frame starts the probe again: nothing in
the game counts the tries or limits their time, and no kind of failure
from the call can stop it.

What the game's code does allow is a probe that ends without reaching
anyone: the call returns 0 with a result whose one target is complete
and not contacted, nothing pending. That is the port's native answer
now (round 249; it was a failure). The game counts the probe as done
at the next frame, takes no measurement from it (so it asks for no NAT
type), releases it, and lets the sign-in task's own status and users
decide the rest. It needs no socket and sends nothing; it is how the
port's probes between machines already end for a target that does not
answer. Offline the transport never starts, and `qos_service_lookup`
does not call it at all (its gate, `g_4cf8d4`, is set only when the
transport starts), so the offline answer stays a failure.

No sign-in in the repository reaches status 1 (the native sign-in task
ends in status 4), so the game does not reach the call yet. Two runs on
scratch trees outside the repository show the difference. Each tree has
round 248's presence cache fix and round 248's scratch answers (the
sign-in task ends connected, the logged-on users call gives the account,
the service information call answers S_OK), none of which is in the
repository. One copy each, plan `xbox-live-sign-in-continue`:

| Run | The probe's answer | The probe calls | Stop |
| --- | --- | --- | --- |
| S1 | this round's (complete, not contacted) | one, 1.5 s after the status became 1; the handle set at the next frame and released 2 s later | `task_succeeded` 2 s after the call; the profile screen; with A, the Xbox Live menu, to the end (no fault) |
| S2 | the old failure (traced) | one a frame from 2 s after the status became 1: the 32nd at 180.6 s, the 64th at 226.4 s, the 128th at 292.8 s; the handle never set | "Signing into Xbox Live, please wait..." from 117.9 s to the run's limit (400 s) |

S1 differs from round 248's S6 only in what the probe gives: the game
takes no measurement from it and makes no NAT type call. The sign-in
goes through either way, as the game's own code decides it.

### Joins with batch 666's fix

Batch 666 (pull request #2153) gives `network_stream_allocate` the
message types' own address (`&g_528000.collection`) in place of
retail's (0x528588). It reached main during round 249 (86ae462bf), after
the first runs, and this branch was not merged with main in the round.
So the joins ran on two scratch trees, each this branch's tree with some
game files replaced: J1 to J8 with that one line changed, M1 to M4 with
main's 23 files of batch 666 (main's source as it is). All without
`--stand-in-stream-types`, two copies from the title each run, one run
at a time:

| Run | Load | Result | Client / host frame over the join (s) | Whole run, host / client (s) | Channel connected after the join began |
| --- | --- | --- | --- | --- | --- |
| J1 | 78-77 | joined, first press | 0.55 / 0.57 | 0.77 / 0.76 | 0.43 s |
| J2 | 77-55 | joined, first press | 0.44 / 0.47 | 0.66 / 0.61 | 0.36 s |
| J3 | 55-38 | joined, first press | 0.25 / 0.21 | 0.38 / 0.38 | 0.19 s |
| J4 | 38-50 | joined, first press | 0.32 / 0.33 | 0.42 / 0.39 | 0.29 s |
| J5 | 60-127 | joined, first press | 0.70 / 0.79 | 1.20 / 1.09 | 0.58 s |
| J6 | 127-93 | joined, first press | 0.67 / 0.70 | 0.98 / 0.91 | 0.55 s |
| J7 | 93-93 | joined, second press (the first met a browser that had just dropped the host's game, round 245's item, and made a game of its own) | 0.74 / 0.86 | 0.91 / 0.87 | 0.74 s |
| J8 | 93-95 | joined, first press | 0.80 / 0.87 | 1.02 / 0.93 | 0.81 s |
| M1 | 127-102 | joined, first press | 0.87 / 1.02 | 1.18 / 1.10 | 0.74 s |
| M2 | 102-100 | joined, first press | 0.74 / 0.74 | 1.10 / 1.12 | 0.63 s |
| M3 | 100-150 | joined, first press (4 requests, the last 4.5 s after the join began) | 1.14 / 1.35 | 1.52 / 1.34 | 1.03 s |
| M4 | 150-128 | joined, first press | 1.02 / 1.28 | 1.82 / 1.64 | 0.89 s |

All twelve joined, with no fault: the fix alone carries the join's
stream messages. `system_link_test.py` passes on both trees (8, 13, 7,
10 and 19 checks): on main's source as it is in the repository, and on
the first tree with its own stand-in switched off. The frames are much
shorter than round 248's (0.21 to 1.35 s over a join against 1.60 to
3.64 s), from the speed work on the port's drawing merged since and, in
J1 to J4, a less loaded machine (J5 to J8 and M1 to M4 ran at round
248's load, 93 to 150). M3, at load 150 and 1.1 to 1.35 s a frame,
needed four requests, the most of any run; it still joined well inside
round 248's two host-side limits (2 s for the channel, 6 s for the
joining machine). The tests' stand-ins stay until main has the fix;
after it they do nothing, as no stream holds 0x528588 then. (They went
in round 250, below.)

### A port the copy cannot bind

Lane 3's round 391 found a pair of copies that failed with no message:
another run held some of the host's ports, and the joiner never saw the
host's game. The game reads no reason from a failed bind
(`function_b4ed0`), and `network_link_open` (0x92bf0) then closes the
link's other ports and leaves the link closed, with nothing on the
screen. The port now prints a line for it (`online_host.c`'s
`port_net_report_bind`, from the game's bind and from the port's own
probe port; see "Settings"). Run B1: one copy with its base's game port
1001 held by another program: at 0.2 s,

    port online: ERROR: cannot bind the game's port 1001 (the host's port 27101): Address already in use (error 98)

and nothing else; the game itself went on to make a game and show its
lobby (140.9 s), which no other copy could have found. `menu_run.py`'s
summary lists such lines for each copy. The native test checks the
line with a port another socket holds (2 checks).

This section used to say that the link then stays closed for the whole
run, because `function_08e090` had no caller. It has one: `function_8d9f0`
hands it to the transport (`src/unknown_08d9f0.cpp`), which calls it each
time it starts anew, and the link is opened then as at the network
start-up (`network_link_initialize`). So the link stayed closed until the
network went away and came back, which on a PC may be never.

Since lane 15's round 256 a copy gets over it by itself. While one of the
game's ports is taken, the link reads as down, as with no cable: the
system link item of the main menu then shows the game's own message that
there is no network, in place of an empty list of games. Once a second
the port is tried again, and when it is free the link reads as up, the
game starts its transport, and its ports are opened (`port_is_taken` in
`online_native.cpp`; 3 checks of the native test). A second copy with the
same port base is the usual case: the first plays, the second says there
is no network, and it is in the network a second or two after the first
is closed. In a run from the title, with port 1001 held by another
program, the system link item gave the message; 0.4 seconds after the
port was let go the transport started, and the same item then led to the
list of games. With two real copies on one base, on Linux and as Windows
programs, the second was in the network within a second of the first
ending. To play with both on one PC, give each a base of its own
(`PORT_ONLINE_PORT_BASE`, `PORT_ONLINE_LINK_BASES`).

## The stream types checked, joins on the branch, the search's drop-out, map L without boot requests, and the speakers (round 250)

### The streams' message types: a check in place of the stand-in

Main's batch 666 is in this branch: `network_stream_allocate` (0x82150)
stores `&g_528000.collection` in each stream it hands out, where retail's
code has that object's own address, 0x528588. So the three stand-ins for
it are gone: `menu_run.py --stand-in-stream-types` and the C stand-ins in
`system_link_test.cpp` and `system_link_game_test.cpp`. In their place
(lane 3's round 392 asked for it) each test compares the pointer with the
object's address: every frame it looks at each stream the game has handed
out (`active`), and one check at the end of a join (the system link
test, on both copies) or of each game's frames in the map (the game test)
fails if any frame found another address. The first form of the check
looked at all 15 streams right after the network's memory stage, where
none is handed out yet and each holds a null pointer, and failed (run G1
below); free streams are not looked at.

`system_link_test.py` on this branch: 8, 13, 7, 11 and 20 checks pass
(one more each for the two join copies); each join copy saw one stream
handed out, naming the object.

### Joins from the menus on this branch

Two copies from the title each run (`--copy host=system-link-host --copy
client=system-link-join --taps --join-failures 1 --end-after-join 20`,
`--port-opt 3`), with no stand-in, one run at a time, on this branch's own
source (batch 666 merged):

| Run | Load | Result | Client / host frame over the join (s) | Whole run, host / client (s) | Channel connected after the join began |
| --- | --- | --- | --- | --- | --- |
| J1 | 84-99 | joined, first press | 0.71 / 0.86 | 1.22 / 1.02 | 0.52 s; 2 requests |
| J2 | 99-102 | joined, first press | 0.81 / 0.74 | 0.95 / 0.99 | 0.68 s; 2 requests |
| J3 | 102-133 | joined, second press: the first met a list the host's game had just left (frames 1.10 / 1.43 s over that press) and made a game of its own | 1.20 / 1.20 | 1.31 / 1.21 | 1.06 s; 3 requests |
| J4 | 133-88 | joined, first press | 0.68 / 0.78 | 1.07 / 0.94 | 0.65 s; 2 requests |

All four joined, with no fault; the joining session reached state 3
(joined) 3 to 5 s after its join began. J3's lost press is the search's
drop-out below, with the host at 1.43 s a frame.

### The joining copy's search drops a game after 2 s (lane 3's note)

The system link list is the search's results, and the search keeps a game
only while it hears from it. `function_b2ea0` (`src/unknown_0b3570.cpp`),
each update of the joining copy: when more than 1500 ms have passed since
its last query it broadcasts a new one (to port 1001), and it clears any
game it has not heard from for more than 2000 ms. Both times are the
network clock of the joining copy's own frame (`g_51054c` while the
network runs, else `GetTickCount`). The host answers a query when its
link reads it, once in each of its frames (the message handler's type 2,
`function_093fa0`), and the joining copy takes the answer when its link
reads it, once in each of its frames (type 3,
`network_message_handler_handle_session_query` 0x940b0 and
`function_0b2fc0`, which stamps the game with that time). So between two
answers there are at least one query period, rounded up to the joining
copy's next frame, plus up to one host frame to answer, plus up to one
joining frame to take the answer:

- with frames of a few hundredths of a second (a console) the answers come
  every 1.5 s and the game stays;
- with frames of a second or more on either copy, the time between two
  answers often passes 2 s: at an update in that gap the game leaves the
  list, and it comes back with the next answer. A host whose frames take
  2 s or more is out of the list now and then even with a fast joiner, and
  a joiner whose own frames take a second or more sends its queries late.

The list (`function_252ed8`) is made again from the results at each
update; when the number of games changes, it sets its focus again from
the entry focused before, which a dropped game cannot be, so the focus
goes to "Create New Game". An A pressed then makes a game of its own. A
script that joins must press A in the read right after the move that
focuses the host's game (`menu_run.py`'s join step does: `tap dpad-down
a-button`, round 248), and check whether the press joined or made a game
(the runner looks for a key made, and goes back and tries again). Faster
frames are the cure; nothing in the port's networking holds a game back.

### No X while dead, on map L

Since round 248 a copy's gamepad presses X only while its player is alive
(`pad_frame`): a dead, betrayed player's X inside the boot window asks
the game to boot the betrayer (`function_14d3a0` ->
`game_engine_boot_player`; lane 12's round 277). Since round 250 each
copy also counts what the game does with it, from the players' flags
word (+2) on every frame in the map: flag 0x200 goes on with a boot
request (one check a game: none may come), and flag 0x400 goes on when
the window is open and X is up (printed and counted, to show whether a
run tested the gate at all).

Map L (game type 5, `--actions 3 --clients 3 --map-seconds 70`, two
games a run, on a scratch copy with stops 5 and 6 answered): 9 runs,
18 games, **no boot request on any copy** and no machine lost. G2 to G9
passed every check (G1 failed only the first form of the stream check
above). In G9's first game the window opened for three dead players at
once, each on its own copy; X stayed up and nobody was booted. The window opens only after one console's third team kill (lane
12's round 279), so most 70 s games open none (G5 to G8: none).

### The speakers (round 250)

The game plays a remote talker on the speakers (the engine's port 4) in
a game, by the talker's route to each local player (`function_57eb0`
0x57eb0, `src/network_voice.cpp`): the radio (bins 0 to 2) or a talker
in reach (bins from the talker's place, `function_58590` 0x58590); a
route to a headset turns the talker on at that headset's port instead,
and gives bin 2 alone for port 4 (`function_583c0` 0x583c0). It turns a talker on
the speakers with playback priority 0 and off with -1 (the only two
values it gives). Voice mail goes to the speakers when the voice message
screen forces it (`voice_play_voice_mail` 0x538e0). Lane 11's voice
source (`port/sound/voice_source.h`) is the sound device's side of it.
Now:

- the engine passes port 4's priority (on unless -1) and the talker's
  bins on to the host side (`port_voice_speakers_enable`,
  `port_voice_speakers_route`), which hands them to the voice source
  (`sound_voice_enable`, `sound_voice_route`); a headset's port leaves
  the speakers alone;
- every frame of a remote talker's that carries speech is decoded with a
  decoder of the talker's own and fed to the voice source
  (`sound_voice_feed`, 160 samples at 8,000 a second), whether a headset
  takes it too or not: the voice source plays it only while the game has
  the talker on. A frame the engine gave up is filled in by the decoder
  once the talker has spoken, as the headset fills it. A frame of the
  scripted headset (its marker and a good check word) carries no speech
  and is not fed;
- voice mail the game forces onto the speakers goes the same way, as
  the talker 16 plus the port, which the voice source starts on.

`build_test.py` links the host side without the sound device, so
`voice_speakers_test_stand_in.c` stands in for the voice source there and
records the calls; the native test checks them (11 checks: the bins on
port 4 and not on a headset's port, priority 0 and -1, a frame of speech
fed as 160 samples, a scripted one not fed, nothing taken while off, and
a message of speech the game sends to the speakers, fed as talker
17). In the game image the
sound device's own voice source takes them. Main's mixer does not yet
call `sound_voice_mix`, so the speakers' voice is fed but not heard
until lane 11's mixer step is on main.

## The speakers heard, in the lobby and in the map (round 251)

Round 250 fed the speakers' voice to the sound device's voice source;
main's mixer did not take it yet. Lane 11's mixer step (one call to
`sound_voice_mix` in `port/sound/mixer.c`, on lane 11's branch) makes it
heard. The game test now checks it: `--speak FILE --speakers` gives the
last client no headset at all.

Where the game sends a talker with no headset there (`src/network_voice.cpp`):

- In the lobby, `function_57960` (0x57960): a local player's route is a
  headset (1) only when the player has one (`voice_get_unknownEE`,
  `function_57d60` 0x57d60); with none it is the radio (2), and
  `function_57eb0` (0x57eb0) gives the talker bins 0 to 2 on port 4 and
  priority 0 there. The profile's "voice through TV" (port state 1) gives
  the same; only port state 3 gives none.
- In the map, `function_56df0` (0x56df0): a talker in reach is routed by
  its place (3): `function_58590` (0x58590) gives port 4 the bins from the
  talker's place (`function_586f0` 0x586f0). That goes to the speakers
  whether the listener has a headset or not.

What the copy with no headset checks: the game has the talker on at the
speakers (`port_voice_speakers_on`, in the map with the bins it gave:
`port_voice_speakers_bins`), every frame of the talk is fed
(`port_voice_speakers_fed`), and at the end the voice source holds none
of it (`port_voice_speakers_held`, which is `sound_voice_held`: it goes
down only while the sound device's mixer takes the voice source). Its
sound device writes its whole output to `speakers.wav`
(`HALO2_PORT_SOUND_WAV`). The script compares how loud that is with the
file every 20 ms, as it does an earpiece's, at 0.6 of 1 or better, since
the game's own sound is in it too. The sound files are deleted once they
are judged. With map frames long enough (`--map-seconds 20` for a 4 s
file) and no `--actions`, the host speaks again in the map: after 10 s
the gamepads rest, the host puts the others just inside its reach
(`voice_place`, as for `--voice`; it waits until the talk begins for its
own player to have a unit on foot), and it talks from 12 s on. Where it
finds no level ground inside the reach a player stays where it was, so
each copy judges by where its player stood while the host talked, as the
voice turns do. Inside the reach the checks above apply. Outside it,
nothing of the talk may be fed to the speakers or held there, since the
talker's game sends a listener out of reach nothing. At the edge the
copy only prints.

The runs used a scratch tree: this branch, lane 11's `port/sound` and
lane 12's `port/runtime` from their branches, and round 242's stops 5 and
6 patch. They spoke round 242's 4 s speech file on the first
multiplayer map by name, in one game.

| Run | Copies | The copy with no headset, in the lobby | Its whole output against the file | The copy with no headset, in the map |
| --- | --- | --- | --- | --- |
| S1 | host, 2 clients | talker on in 342 of 342 frames; 207 frames fed; the voice source held at most 846 samples, 0 at the end | 0.96 (the earpiece client: 0.97) | (no map talk) |
| S2 | host, 1 client with no headset | 341 of 341; 207; 996, 0 | 0.95 | (no map talk) |
| S3 | host, 3 clients | 341 of 341; 207; 1092, 0 | 0.95 (the earpieces: 0.97, 0.97) | (no map talk) |
| S4 | host, 2 clients, 20 s in the map | 341 of 341; 207; 803, 0 | 0.97 | 5.9 from the talker: on in 170 of 170 frames, bins 0, 1, 4 and 2 (-110 to -789); 206 fed; held at most 487, 0 at the end |
| S5 | as S4 | as S4 | 0.95 (the earpiece: 0.97) | not placed (no level ground), 15.25 away: the first form of the map check failed: its game rightly took nobody as talking |
| S6 | as S4, the reach rule | as S4 | 0.99 (the earpiece: 0.97) | outside, 31.7 away (the host's player had no unit on foot at 10 s): nothing fed, nothing held |
| S7 | host, 3 clients, 20 s in the map | as S4 | 0.97 (the earpieces: 0.97, 0.99) | inside, 7.4 away: on 171 of 171, 4 bins; 206 fed; 0 held at the end |
| S8 | as S4, the host waits for a unit | as S4 | 0.97 (the earpiece: 0.98) | inside, 9.1 away: on 170 of 170, bins 0, 4, 5 and 2 (-1696 to -2345); 206 fed; 0 held at the end |
| S9 | as S7, the host waits for a unit | as S4 | 0.97 (the earpieces: 0.99, 0.99) | inside, 8.4 away: on 170 of 170, 4 bins; 206 fed; 0 held at the end |
| L1 | as S8, over the worse link (`--lag 50,20,10`) | 340 of 340; 207; 1134, 0 | 0.96 (the earpiece: 0.99) | inside, 8.5 away: on 171 of 171, 4 bins; 205 frames came and 208 were fed (the decoder fills a frame given up); held at most 2585, 0 at the end |
| P1 | host, 2 clients, round 243's 167 s passage | 10074 of 10074; 8242 (all the microphone gave); 1008, 0 | 0.97 in its 16 parts of ten seconds (the worst 0.94), every part at the whole's place; 0.97 as a whole (the earpiece: 0.98 in parts, parts within 20 ms) | (no map talk) |
| C1 | as S1, with main's `port/sound` | on, 207 fed, but **8000 held at the end** (the source's whole second): fail | **0.39**: fail | (no map talk) |
| C2 | as S4, with main's `port/sound` | the same: 8000 held, fail | **0.30**: fail | on, 4 bins, 206 fed, **8000 held**: fail |

- So the speakers are heard with lane 11's mixer step, in the lobby on
  the radio's bins and in the map at the bins the game gives from the
  talker's place. Without the step the talk is fed and never played (C1,
  C2). Until that step is on main, `--speakers` fails on main in exactly
  those checks.
- The voice source keeps time with the talk: over the passage of 167 s
  it never held more than 126 ms, and no part of the output moved from
  the whole's place, where an earpiece's queue moves parts by up to
  20 ms. A long file's output is judged in parts of ten seconds, as an
  earpiece's is.
- A client with a headset has the talker off on the speakers in the
  lobby (0 frames on: the headset takes it). In the map, inside the
  reach, it had the talker on there as well (168 to 170 frames of 170,
  with its own bins): the game plays a talker in reach on the speakers
  for everyone near it. Outside the reach the game had nothing fed. The
  no-headset copy kept the lobby's radio bins on there, with nothing to
  play.
- In the same scratch tree, with lane 12's round 279 voice patch applied
  to `voice_sound_windows.c` (on `port/runtime/host_wave.h`), the game's
  Windows images link with 0 names missing, and `build_test.py --windows`
  builds and links both tests. They were not run under Wine this round.

## The speakers on the port's next merge, and the game source as it is (round 252)

Main still had neither lane 11's mixer step nor lane 12's
`port/runtime/host_wave.h`. The coordinator's next port merge has both,
with this folder as of round 250. The runs below took that merge's
`port/` with this folder (round 251) laid over it, and lane 12's round
279 voice patch on `voice_sound_windows.c`. The patch needs
`host_wave.h`, so this folder does not have it yet. Since round 250, no
file has been changed by both the merge and this folder.

The game source as it is. Earlier rounds' map runs used round 242's
scratch patch for stops 5 and 6. Neither stop needs it now:

- link.py's own stand-in passes stop 5: `--stand-in g_484b38` (stop 8
  in `port/link/README.md`);
- the port's loader passes stop 6: it reads the physics library's
  start-up values in place from the player's executable, named in
  `HALO2_PORT_XBE` (stop 9 there).

The game test's script now asks link.py for that stand-in itself
(`--no-stand-in` leaves it out). After the run it prints a note for any
copy that had no start-up values, and for any copy whose image has no
stand-in (an earlier link kept by `--reuse`). A Windows copy gets
`HALO2_PORT_XBE` as Z: and the path, as it gets the others.

The runs spoke round 242's 4 s speech file on the first multiplayer map
by name, in one game. The client columns are the copy with no headset
(`--speakers`): in the lobby, how many frames the game had the talker on
at the speakers, how many frames were fed, and what the voice source held
at most and at the end; then how closely its whole output follows the
file.

| Run | Tree | Copies | Lobby | Output against the file | In the map |
| --- | --- | --- | --- | --- | --- |
| S1 | the merge, with the stops patch | host, 2 clients, 20 s in the map | 340 of 340; 207; 915, 0 | 0.98 (the earpiece: 0.97) | inside, 8.68 away: on in 170 of 170, bins 0, 4, 5 and 2 (-1029 to -1637); 205 fed; held at most 450, 0 at the end |
| S2 | the same | host, 3 clients | 341 of 341; 206; 916, 0 | 0.95 (the earpieces: 0.99, 0.99) | inside, 7.91: 169 of 169; 206; 541, 0 |
| L1 | the same, `--lag 50,20,10` | host, 2 clients | 340 of 340; 207; 1203, 0 | 0.94 (0.98) | inside, 8.49: 171 of 171; 208 fed; 1975, 0 |
| P1 | the same, round 243's 167 s passage, 10 s in the map | host, 2 clients | 10093 of 10093; 8244 (all of it); 1150, 0 | 0.97 in 16 parts (the worst 0.95, all within 20 ms of the whole's place); 0.95 as a whole | (no map talk) |
| M1 | the merge, the game source as it is (the stand-in and `HALO2_PORT_XBE`) | host, 2 clients | 341 of 341; 207; 910, 0 | 0.94 (0.97) | inside, 8.78: 170 of 170; 205; 440, 0 |
| C1 | this branch as it is (main's `port/sound`), the game source as it is | host, 2 clients | 341 of 341; 207; **8000, 8000**: fail | **0.39**: fail | inside, 8.77: 170 of 170; 206; **8000 held**: fail |
| C2 | as C1, without `--speakers` | host, 2 clients (both earpieces) | (none) | the earpieces: 0.97, 0.97 | pass |

- On the merge, the speakers pass in the lobby, in the map, with three
  clients, over the worse link and over the long passage, as they did
  in round 251's scratch tree. They pass on the game source as it is
  too (M1). So once the merge is on main, `--speakers` passes on main
  itself, given the player's executable.
- On this branch as it is, the game test runs on the game source with
  nothing patched (C2 passes). `--speakers` fails only in its two
  "played it all" checks and the output comparison (C1), until the
  mixer step is on main.
- The script's new default and its notes, checked on this branch:
  - without `HALO2_PORT_XBE`, every copy is noted as having no start-up
    values, and the host faults in `function_31c7d0` (0x31c7d0) on the
    map's first tick: stop 6 (N1);
  - a fresh link with no `--link-arg` has the stand-in in all four
    copies and passes (N2, with the executable);
  - an image linked without the stand-in and kept by `--reuse` is noted
    (N3, in the scratch tree, whose stops patch let it pass all the
    same).
- A client with an earpiece had the talker on at the speakers in the
  map as well (S1: 168 of 170 frames), as in round 251.
- In P1 the earpiece's parts were within -20 to +40 ms of the whole's
  place (the worst part 0.80, 0.97 over all the parts). The machine's
  load was 80 to 135 throughout. The speakers' parts stayed within
  20 ms.
- With the voice patch, the merge's Windows images link with 0 names
  missing (both C libraries), and `build_test.py --windows` builds and
  links both tests. They were not run under Wine. `port/library/startup.c`,
  which did not build for Windows in round 251, builds there now.

## The speakers on main, and the headset on the host layer's wave calls (round 253)

The port merge is on main now: lane 11's mixer step, lane 12's
`port/runtime/host_wave.h` and this folder as of round 250. This folder
(rounds 251 and 252) merged into it with no file changed on both sides.

Lane 12's round 279 voice patch is applied: `voice_sound_windows.c` no
longer loads the multimedia library and looks up its 13 wave calls
itself. It asks the runtime's host layer for them
(`port_host_wave_calls`) and uses the host layer's forms of a sound and
of a block, so the forms are declared once. The headset needs both of
the table's sets whole (the seven microphone calls and the six earpiece
calls); with either set short it stays silent, as it did when the
library was missing. The host layer keeps a library once loaded, which
the old code did too.

The runs used the tree as it is: main, this folder, the patch, and
nothing patched in the game source. The physics start-up values were
read in place from the player's executable (`HALO2_PORT_XBE`), and the
test asked link.py for its stand-in. Each run spoke round 242's 4 s
speech file on the first multiplayer map by name, with a host and two
clients, 20 s in the map and one game (`--speak FILE --speakers
--clients 2 --one-game --map-seconds 20`). The columns are as in round
252's table, for the client with no headset.

| Run | Copies | Lobby | Output against the file | In the map | Result |
| --- | --- | --- | --- | --- | --- |
| A1 | POSIX programs | 339 of 339; 207; 743, 0 | 0.98 (the earpiece: 0.99) | inside, 7.94 away: on in 170 of 170, bins 1, 4, 5 and 2; 207 fed; 702, 0 | pass (menu 3, host 33, clients 31 and 38) |
| W1 | Windows programs under Wine (`--windows`, msvcrt) | 315 of 315; 208; 1009, 0 | 0.95 (the earpiece: 0.97) | inside, 8.24: on in 163 of 163, bins 0, 1, 5 and 2; 206 fed; 963, 0 | pass (the same checks; every copy ended by itself, exit 0) |

- `--speakers` passes on main itself now, with nothing patched in the
  game source. In round 252 it failed on this branch's tree, which had
  main's old mixer (8000 held, 0.39).
- The client with an earpiece had the talker on at the speakers in the
  map as well (A1: 166 of 169 frames; W1: 164 of 167), and on in no
  lobby frame, as in rounds 251 and 252.
- The Windows build of the port's own code now has 72 of its 73 files:
  only the Linux gamepad backend is left out, by rule.
  `port/library/startup.c` builds there now. Both Windows images link
  with 0 names missing.
- `build_test.py --windows --wine` runs both tests under Wine with the
  patch, using either C library: 103 and 286 checks pass. The native test
  speaks through the stand-in wave library (`port_test_wave.dll`), so
  it checks the patched headset on the host layer's loader. The
  microphone sends only the words, and both words are heard through
  it. When the stand-in has nothing to record from or play on, the
  headset is silent (since round 301 of the runtime's lane it also looks
  for a device every two seconds).

## The sound output and the headset on one library (round 255)

A player's copy on a desktop plays the game's sound and its headset
through the host's own sound at once. The two had never run together:
every earlier run gave one of them a sound file. On Windows both now
take the wave calls from the runtime's one loader (the headset since
round 253, the sound device's output since lane 11's round 257), which
keeps one copy of a library for the whole program. On a POSIX host each
loads the sound server's simple client library by its name.

`system_link_game_test.py --host-sound` (also spelled `--wave-devices`)
runs round 253's game with the speakers, with both on the host's sound:

- Every game copy's sound device plays its whole output through the
  host's calls: the wave output on Windows, the sound server on a POSIX
  host. Each copy with a headset has its earpiece there too, and a
  client with a headset records from there as well (silence). The host
  still speaks the file: a device records from the moment it opens, and
  the talk begins much later.
- The library is the native test's stand-in (`online_native_test_server.c`),
  named in both the sound output's setting and the headset's. It now
  takes the sound output's form as well as the headset's, keeps a
  playing stream's pace and, on Windows, the output's pause and
  restart. It writes what each stream takes to the copy's folder
  (deleted after the run), and numbers every stream it opens in one
  count for the process. A count that runs on from the sound output's
  device into the headset's shows that one copy of the library served
  both.
- The script judges the earpiece's sound and the speakers' whole output
  against the spoken file, as it judges round 253's sound files, and
  checks each copy's list of streams.
- `--host-sound system` (Windows only) names no library, so both users
  get the system's own from the runtime's loader (here Wine's). For
  these copies Wine has only its driver for the kernel sound library,
  and that library's one device is its null device: it takes samples,
  plays nothing and records silence. So nothing is judged by ear.
  Instead:
  - the sound output is asked for by its automatic choice, which names
    what it took: it must be the wave output;
  - no copy may say that a device could not open or stopped;
  - Wine's trace of the libraries each copy loads must show the
    system's wave library and that sound driver loaded once.

The runs: the test's default map (the first multiplayer map by name), a
host and two clients, round 242's 4 s speech file, 20 s in the map, one
game. The physics start-up values were read in place from the player's
executable, and the game source was as it is. One link served every run
(`--reuse`). The machine's load from other work was 92 to 159.

| Run | Copies | Library | Earpiece / speakers' whole output against the file | Streams in one count | Result |
| --- | --- | --- | --- | --- | --- |
| W2 | Windows programs under Wine | the stand-in | 0.96 / 0.98 | host: output, earpiece; client: output, microphone, earpiece; the speakers' client: output | pass (menu 3, host 33, clients 31 and 38) |
| W3b | Windows programs under Wine | the system's own (Wine's), null device | not judged | every copy: the automatic choice took the wave output; the wave library and the sound driver each loaded once; no device failed | pass (the speakers' client 35: see below) |
| A2 | POSIX programs | the stand-in | 0.97 / 0.98 | as W2 | pass (35: see below) |
| A3 | POSIX programs, with the safe walk below | the stand-in | 0.99 / 0.98 | as W2 | pass (38) |
| A4 | POSIX programs, with the safe walk; sound files as in round 253 | none | 0.97 / 0.97 | none | pass (38) |
| W4 | Windows programs, with the safe walk | the stand-in | 0.97 / 0.97 | as W2 | pass (38) |
| W5 | Windows programs, with the safe walk | the system's own, null device | not judged | as W3b | pass (38) |
| W6, A6 | Windows programs (W6) and POSIX programs (A6), with the safe walk; two games, back to the lobby between them | the stand-in | W6 0.99 / 0.91; A6 0.99 / 0.98 | as W2; each copy's sound output opened its device once for the whole run (101 to 104 s), the end of the first game and the lobby included | pass (host 52, clients 52 and 63) |

- **One copy of the library.** In every copy the stream numbers ran 1,
  2 (and 3) with no gap or repeat: the sound output's device first,
  then the headset's. So one copy of the library served the output and
  the headset of each program, on both hosts. None of the streams was
  closed at the end: the test program ends without releasing the sound
  device or the headset.
- **The speakers.** The speakers' client had the talker on at the
  speakers in every lobby frame. In W2: 339 of 339 frames, 206 frames
  fed, at most 1026 samples held and 0 at the end. In the map it stood
  5.08 from the talker: 170 of 170 frames, the bins 1, 4, 5 and 2, and
  0 held at the end. That is round 253's result, now through the host's
  calls.
- **The output's sound.** The stand-in took 61 to 64 s of output in each
  copy, every frame it was given. The headset's devices were open in
  the same program all that time.

**The talk in the map needs the talker's unit.**

- **What went wrong.** In W3b and A2 the host's player walked off a
  ledge during its ten seconds of walking and fell to its death (it
  fell 13.9 and 13.7). It came back only after the talk had begun (game
  time 513 and 545, against 360).
- **What that did.** The host said "nobody is moved", so both clients
  stood 31 to 50 away, outside the talker's reach. The talk in the map
  then tested only that nothing reaches a listener out of reach: 35
  checks on the speakers' client in place of 38. The test passed, but
  its talk in the map was not tested.
- **The fix.** Since this round the host's walk keeps off such drops in
  a run with the talk in the map (`safe_walk` in
  `system_link_game_test.cpp`):
  - from its first push the host's player faces the world's x axis: the
    test makes the game's own call for a local player's facing every
    frame, as the seat tries do. So the stick's forward is the world's
    x, and its right the world's -y;
  - in every frame whose step of 1.2 would end more than 1 below the
    ground under the player, or over no ground, the stick is let go.
- **The result.** In A3 to A6 and W4 to W6 the host stopped at a drop for
  36 to 209 frames in each game (each game prints where, once, and the
  count), and the talker had its unit when the talk began. In every game
  but one the host then put both clients inside the reach, 5.50 to 8.50
  from it. In W6's first game it found no level ground inside the reach
  for the earpiece's client ("it stays 31.34 from it", the case the test
  already allows), so that copy ran the checks for a listener out of
  reach. The speakers' client ran every check of the talk in the map in
  every game: 38 in a run of one game, 63 in a run of two.
- A host stopped at an edge has a drop on one side, so fewer of the
  places round it are level. That may be why it found none for one
  client in W6's first game (not measured). Runs without the talk in
  the map walk as before.

## The host files in SSE2, and the voice turns' walk and places (round 256)

**The host files' floating point.** `RUNTIME_CC` in `build_test.py`
now names `-msse2 -mfpmath=sse` (lane 7's request, after its round 328).
The port's link reads that list for this folder's C files, so the
game's link, this folder's own tests and GCC's command
(`--compiler gcc`, which takes the same flags) all build them the same
way. Clang's 32-bit target has no SSE by default, so before this the
voice codec's and the speakers' float math was x87 code: 638 x87
instructions in the codec's object and no SSE ones. Now there are 734
SSE ones and 11 x87 ones, which are the float results that the C
convention returns in the x87 register.

- **The tests.** `build_test.py` gives 158 checks offline, 103 + 286
  with `--native`, and 103 + 286 with `--native --compiler gcc`. That
  is the same as before the change, with the same output line for line
  and the same warnings. The Windows build is unchanged: its command
  (the probe's Windows command for port files) names SSE2 already. A
  whole game passed on a fresh link (map A, POSIX, `--speak --speakers
  --clients 2 --host-sound`): the earpiece 0.97 and the speakers'
  output 0.97 against the file. The link's command for each of this
  folder's C files names the two flags, and so do the whole-game tests'
  host file and the stand-in sound library.
- **The codec.** Round 242's three speech files were put through the
  codec as built each way:
  - **The coded frames.** x87 and SSE2 give the same frames for two of
    the files. For the third, one choice goes the other way at frame
    38, and the frames differ from there on, since the encoder predicts
    each frame from the last. Both are valid streams.
  - **The quality** (the segmental signal-to-noise ratio against the
    input) is the same for two files (7.79 and 9.84 dB). For the third
    it goes from 9.24 to 9.44 dB.
  - **Clang and GCC.** In SSE2 they give the same frames and the same
    samples, bit for bit, for all three files. In x87 they did not: 10
    frames of one file differed.
  - **The time.** 23.4 to 20.7 ms a second of speech with clang (11%
    less), and 42.3 to 22.3 with GCC (47% less). Five runs of each,
    taken in turn.

**The walk before the voice turns.** Round 255's safe walk (above) now
runs in `--voice` runs too, when there are no gamepad actions, on every
copy: the host's and the clients'. Each player talks in its own turn
and is placed round the other talkers, and a player that died in the
walk has no unit for a turn or more. Each copy prints the first frame
where its walk let the stick go, and the count before the turns. No
player died in the walk in this round's 23 `--voice` runs, and most
copies stopped at a drop for 5 to 260 frames.

Two more rules came from a failed run (V13 below). On map A the host
began in a nook, its walk let the stick go in 260 of its frames, and
its player went 0.17 in all. So the walk's own check (the host's
player goes more than 1 across) failed on every copy:

- **A wall is not a drop.** The ray from 1 above the player that looks
  for the ground ahead finds nothing when it starts inside a wall or a
  step up, which stops the player and does it no harm. Then a ray from
  3 above decides: ground that it finds 1 or more above the player's is
  a wall or a step, not a drop.
- **The walk must still walk.** When the player has gone less than 2 in
  all by 7 s into the walk, the safe walk lets go for the rest of the
  walk, which goes on as before, and a line says so ("the walk found no
  safe way on"). In the eight runs after this rule it let go twice, both
  times for a client that began at the same place on map A (0.71 and
  1.98 gone). Each then walked 4.9 and 5.7 and lived.

Of the first lines the walk printed after these rules, 18 were "no
ground within 4 below" and 2 were drops of 2 and 3.

**The places of the voice turns.** The host places the other players
when a turn of a placed round begins (`voice_place`). Two faults showed
this round. Neither made a check fail, but both took the placement out
of a turn without a word:

- **Two players on one spot.** Two listeners were often put on nearly
  the same spot. In the first four `--voice` runs, 6 of 24 placed turns
  ended with two players closer than 2 (0.31 to 1.84 apart). Now no
  place is taken within 2 of another player (the talker aside, who is
  the wanted distance away) or of a place given before it in the same
  turn. In the 19 runs after that, 0 of 125 placed turns ended with two
  players closer than 2: the closest pair was 2.06 apart.
- **A place in a kill volume.** In V6, on map B, the host put a
  listener at a place the rays took as level ground, (-36.96 34.12
  -3.40). It died on the next tick, so in the turn where it was to talk
  it had no unit, and the host said "nobody is moved". V3 lost a player
  in the same turn of its run, from the same side of the map (it ran
  before places were printed), and so did round 241's map B run. That
  is 2 of the first 5 map B runs. The game
  tests a unit's centre against the scenario's list of kill volumes
  (`function_1ec500`, 0x1ec500: the list's count at 0x230 of the
  scenario and its trigger volume indices at 0x234, less those that the
  bits of `g_51e9c8` turn off), one volume a tick. The host now asks the
  game's own test of a point in a trigger volume (`function_11c470`,
  0x11c470) for every volume that is on, at four heights up to 1 above
  the ground, and takes no place inside one. It prints how many places
  it refused for a player, and the first of them. In the six map B
  runs after the check, nobody died. In four of them the host refused
  30 places in all, every one in the same kill volume (trigger volume
  0), at y 33.8 to 66.4, the side of the map where the two players had
  died. One was at (-39.65 33.85 -3.40), beside V6's.
- **New lines in the output.** Each "is put" line now gives the place.
  A player that loses its unit gets a line with the game time and where
  it was last ("has lost its unit"). The voice report says how many of
  the others' whole turns had a unit missing.

The `--voice` runs: one game each, three machines and 85 s in the map
unless the table says two (62 s). Every copy read the player's
executable in place (`HALO2_PORT_XBE`), on one POSIX link of the game
source as it is. "Placed turns" counts the turns of a placed round, and
the closest pair is taken from the host's next status line after each
one.

| Runs | Maps | The test | Checks | Placed turns with two players closer than 2 | A player dead after its place | A talker with no unit |
| --- | --- | --- | --- | --- | --- | --- |
| V1 to V4 | A, A (two machines), B, B | the walk on every copy | all pass (host 56, clients 47) | 6 of 24 (0.31 to 1.84 apart) | V3 (map B; its place was not printed yet) | V3 |
| V5 to V10 | A and B in turn | and the places kept 2 apart | all pass | 0 of 39 | V6 (map B: put in the kill volume, dead on the next tick) | V6 |
| V11 to V15 | B, B, A, B, B | and the kill volumes | V13 FAIL: the host's walk stood (above); the rest pass | 0 of 35 | none (places refused in V12 and V15, and later in V19 and V22) | none |
| V16 to V21 | A, A, A, B, A (two machines), A | and the wall and give-up rules | all pass | 0 of 37 | none | none |
| V22, V23 | B, A | the final file (the same code, comments moved) | all pass | 0 of 14 | none | none |

The final test also passed a `--speak --speakers --host-sound` run (A2,
map A): the earpiece 0.97 and the speakers' output 0.95 against the
file, with 38 checks on the speakers' client.

## The seat tries' and the vehicle fire's places (round 257)

Round 256's two rules for the voice turns' places now hold for every
place the host gives in `--actions 3` (the seat tries) and `--actions 4`
(the vehicle fire). One test (`place_refused`) takes the ground under
a place and refuses it when:

- **a kill volume** holds it: the same test of the game's kill volume
  list as the voice turns use (`kill_volume_at`). Under a place beside
  a vehicle it takes the ground the ray finds below, or the height of
  the vehicle's origin when the ray finds none.
- **another player** is within 2 of it: a player who stays where it is
  (one not being put in the same go), or a place given before it in the
  same go.

**Beside a vehicle** (a seat try's places, and the fire's shooter
before it sits): the place is the next of the table as before, but one
that breaks a rule is passed over for the one after it. When all 24
places beside that vehicle do, the player is not put in that try. The
host prints how many places it passed over and why. **In front of a
vehicle** (the fire's other players): a way out with a place that
breaks a rule is passed over, as one whose line is not clear is. When
no way is clear, the vehicle's forward is taken as before only if its
places keep the rules. Otherwise the first way with the ground there
whose places keep them is taken, its lines not clear. When there is no
such way, nobody is put, and the cycle records that. At the end of each
game the host prints its totals: "the place rules: ...".

**One player to a vehicle for the whole try.** The first run (S1L
below) showed a flaw in the seat tries that the apart rule only hid.
The host deals with the seatless players in every frame of a try, not
only in its first one. A player left over in the first frame (more
seatless players than free low vehicles) was put beside a vehicle
already given, in the next frame, one player a frame. In S1L's first
game four players were put beside one vehicle in four frames, and the
host passed over 42 places that were within 2 of a player there. The
players beside one vehicle all held X, one got in, and the others had
lost tries. Round 250's nine runs on map B (lane 12's map L) with the
same settings show the same thing: 11 of their 18 games had a vehicle
given twice in a try (33 such puts, up to four players at one vehicle),
and the copies counted 33 lost tries. Now a vehicle given in a try is
given to nobody else in that try, so a player left over waits for the
next try, as this README has said since round 248. In the seven seat
runs after that (six on map B, one on map M), no vehicle was given
twice. In the six on map B the copies counted 8 lost tries (1.3 a run,
against 3.7 a run in round 250's nine) and 43 tries that met every
condition (7.2 a run, against 6).

The runs: four copies (`--clients 3`) unless the table says three,
each copy reading the player's executable in place (`HALO2_PORT_XBE`),
on one POSIX link of the game source as it is. The seat runs had two games of 70 s, the fire runs one
game of 100 s (three cycles). "Given twice" counts the puts beside a
vehicle already given in the same try (from the host's lines). "Lost"
is the copies' lost tries, summed.

| Run | Map | The test | Checks (host, clients) | Places refused | Given twice | Lost tries | Result |
| --- | --- | --- | --- | --- | --- | --- | --- |
| round 250's G1 to G9 | B, variant 5 | round 250's | | (no rules) | 33 in 11 of 18 games | 33 (0 to 8 a run) | |
| S1L | B, variant 5 | the place rules | 49, 54, 54, 54 | 50, all within 2 of a player but 1 | 6 in 2 of 2 games (up to 4 at one vehicle) | 7 | pass |
| S2L | B, variant 5 | and one player to a vehicle a try | 49, 54, 54, 54 | 4 | 0 | 2 | pass |
| S3M | M | the same | 49, 54, 54, 54 | 0 | 0 | 0 | pass |
| S4L | B, variant 5 | the same | 49, 54, 53, 54 | 2 | 0 | 1 | pass |
| S5L | B, variant 5 | the same | 49, 54, 54, 54 | 8 | 0 | 1 | pass |
| S6L to S8L | B, variant 5 | the same | 49, 54, 54, 54 each | 4, 5, 5 | 0 | 1, 2, 1 | pass |
| F1L | B | the place rules (the one-vehicle change does not touch the fire) | 31, 30, 30, 30 | 0 | | | pass: 3 of 3 cycles fired and hurt |
| F2E | E | the same as F1L | 31, 30, 30, 30 | 2 (beside the vehicle, within 2 of a player) | | | pass: 3 of 3 |
| F3K | K | the same as F1L | 31, 30, 30, 30 | 0 | | | pass: 3 of 3 |
| V1B | B, `--voice`, three copies, 85 s | the final file (the voice turns' code moved, not changed) | 56, 47, 47 | | | | pass: no turn with a unit missing |

In all, the host refused 80 places beside a vehicle: 72 within 2 of a
player who stayed and 8 within 2 of a place given before it. None was
refused for a kill volume on these maps, no way in front of a vehicle
was refused, every player found a place, and no player lost its unit
within 2 s of being put in any run. On map M (two low vehicles) the two players left over now
wait in every try. Round 248 saw the other side of this there: the
copies of players 2 and 3 found the same two vehicles beside their
players, held X and never sat.

## Places in a kill volume, the seat tries on map E, and the sign-in on main (rounds 258 and 260)

Round 257's place rules (above) refused no place for a kill volume in
any run, so that part of `place_refused` had only been compiled. Round
258 looked for maps and vehicles where it can run, made a run where it
must, and found the seat check failing on map E. Round 260 finished
that work. The letters name maps as before; maps J, N, P, R and S are
five more of the multiplayer maps.

### The place survey (round 258)

Once a game the host lists, for every vehicle (in the seat tries) or
every armed vehicle (in the fire), how many of the 24 places beside it
and how many of the ways out in front of it (every distance, heading and
shift the fire tries, with the ground there) are in a kill volume. It
also prints each kill volume the map has switched on: its box's centre
and size, and how far the nearest of those vehicles is from the box. In
15 runs on 12 maps, the maps with vehicles (A, B, C, E, K, M and Q) had
**no** place beside a vehicle and **no** way in front of one in a kill
volume. The nearest box was 8.6 from a vehicle on map A, 23.9 on map
B, 14.1 on map C and 14.7 on map E. Maps K, M and Q have no kill volume
switched on, and maps J, N, P, R and S have no vehicle. So in a plain
run on these maps the kill volume rule has nothing to refuse, which is
why round 257's runs refused none.

### Moving a vehicle to a kill volume's edge (`--kill-edge`, rounds 258 and 260)

With `--actions 4 --kill-edge` the host moves the fire's first vehicle
(the first armed one, where the first cycle's shooter is put) once, at
game time 150, before the first cycle. It goes onto the ground just
outside an upright side of a kill volume's box, with its left side
towards the box, through the game's own move call. The first place of
the table (on the vehicle's left, 0.9 away) and the left-hand places of
the ways in front then stand in the volume, and the rules must pass
over them. The host takes the spot nearest to the vehicle (a metre up
or down counts as 4 along the level) that:

- has ground under it, and that ground is no more than 8 below the
  ground under the vehicle (round 260);
- is not in a kill volume itself;
- has level ground, within 0.3 and out of every kill volume, 1.5 ahead,
  1.5 behind and 1.2 to the right;
- puts the table's first place in that volume.

When no spot passes all of these, nothing is moved and the extra check
is not made. When the vehicle was moved, the host must refuse at least
one place in a kill volume, beside the vehicle or in front of it (one
more host check).

- **Map B** (rounds 258 and 260): the vehicle goes about 23 to a side
  of a long box (95 by 15). In each run two of the shooter's places
  beside it per put and two ways in front were refused (in the volume).
  Every cycle's shooter sat and fired, and two or three of the three
  hurt another player.
- **Map E**: the nearest spot that keeps the rules is on a roof 21 above
  the street, beside a volume up there. Two places beside the vehicle
  and one way in front were refused, and every cycle's shooter sat and
  fired. One player put in front of the vehicle dropped off the roof and
  died before the first fire.
- **Map C**: no spot, nothing moved.
- **Map A**: round 258's first form took a spot on a slope beside a
  small volume. The vehicle slid into the pit below and every place
  beside it was then in the volume, so no cycle had a shooter. The
  level-ground rule then took a spot at the foot of the cliffs, 26 below,
  beside the box under the whole map, and the shooter put there died
  before the fire. Round 260's limit of 8 refuses that spot, so on map A
  nothing is moved.

Round 260's run on map A showed the rest of the path without a move.
Map A's only armed vehicle stands nose up (25 degrees). During the
first cycle it went down into the volume under the map, and the shooter
and one other player died there. In the other two cycles all 24 places
beside it were in that volume. The host refused all of them (480 places
over 20 tries) and put nobody there. That is the first run in which "not
put" happened. The fire check passed on the first cycle.

### The seat tries on map E: a vehicle nobody gets into (rounds 258 and 260)

Round 258's seat runs (`--actions 3`, two games of 70 s) on map E
failed the seat check in four runs of four. Each time one or two client
copies' players had tries that met every condition and never sat. The
same settings on map B passed. Map E's three low vehicles (5 seats each)
stand side by side, 1.9 and 2.5 apart. To see what happened to each of
them, the host now prints a line for each vehicle at the end of each
game's seat tries: its seats, its first place, how upright it is, how
many times a player was put beside it and in how many frames of the
tries a player rode it. In round 258's last run on map E, one of the
three got 17 puts and no rider in each game (the middle one in the
first game, the end one in the second).

Round 260 sets such tries apart, in the same way as the lost tries,
**one seat window at a time** (the 9 s of tries in each 40 s cycle).
Every copy counts, for each vehicle, the frames of the window in which
some player rides it, and its own tries at that vehicle that met every
condition. When the window ends, its tries at a vehicle **no player got
into in that window** do not count as misses, but only when some other
vehicle was ridden in the window. The copy prints them on their own
line ("the seat tries at a vehicle no player got into in that seat
window, ..."). When no vehicle was ridden in a window, its tries still
count, so a game in which no seat works still fails.

The first form of the rule worked a game at a time. It was not enough.
In round 260's first run on map E (SE1), all three vehicles were ridden
at some time in the first game. Player 3 was put beside the middle
one in five tries of the first window (0.9 on its side, then 1.3 behind
it), held X, and did not get in. Nobody got into that vehicle in the
first window, while its neighbours stood beside it. In the second
window, after one of them had been driven off, player 1 did, and in the
second game player 3 did. So the window is the right unit: vehicles
move between windows, and within one window the middle vehicle stays
where nobody can get in from the table's places. Map B's three vehicles
also stand side by side (1.9 and 2.6 apart), but there the middle one
(a 6-seat vehicle) is entered from the first window on.

Two more changes of round 260 to the seat tries:

- **Upright vehicles only.** A vehicle whose up vector's upward part is
  below 0.5 (on its side or back) is not one a seat try may use, on the
  host or on any copy. In round 258's last run on map E and in round
  260's SE4, a vehicle of the three ended a game on its back (-0.9).
- **Where the misses were.** A copy that fails the seat check now prints,
  under its `stop:` line, at which vehicles its counted tries were, with
  the frames of the tries in which that vehicle was ridden and how
  upright it is at the end.

The miss left in most games on map E is one player's first tries. The
host puts player 3 on the end vehicle's left, 0.9 from it, which is the
2.5-wide gap between the end vehicle and the middle one. The copy turns
to the nearer vehicle and holds X. It does not get in from there, and
the host's next put (beside the middle one, on its right) leaves it in
the same gap. The end vehicle is ridden later in the same window, from
its open side, so those two tries count. In SE5 and SE6 that was the
only miss, in both games. On map B the middle vehicle of three is
entered from a place 1.75 from its neighbour, so a rule that only keeps
places away from other vehicles has nothing to go on yet.

The runs: four copies (`--clients 3`), each reading the player's
executable in place (`HALO2_PORT_XBE`), on one POSIX link of the game
source as it is. Seat runs: two games of 70 s (the survey runs one).
Fire runs: one game of 100 s (three cycles). "Kill volume" counts the
places beside a vehicle and the ways in front of one that the host
refused for a kill volume. "Set apart" counts the copies' tries set
apart by the rule above.

| Run | Map | The test | Checks (host, clients) | Kill volume | Set apart | Result |
| --- | --- | --- | --- | --- | --- | --- |
| round 258's survey runs (15) | A, B and C twice each, E, J, K, M, N, P, Q, R, S | the survey (`--actions 3`, one game) | 28 to 30 each | 0 | | 14 pass; on map E one copy's seat check fails |
| round 258's K1B, K2B, K3B | B, variant 5 | `--kill-edge` | 32, 30, 30, 30 | 4 and 2 each | | pass: 3 of 3 cycles sat and fired |
| round 258's K2E, K3E | E | `--kill-edge` | 32, 30, 30, 30 | 2 and 1 each | | pass: 3 of 3 |
| round 258's K2C | C | `--kill-edge` (no spot) | 31, 30, 30, 30 | 0 | | pass |
| round 258's K2A, K3A | A | `--kill-edge`, round 258's forms | 30 of 32, 30, 30, 30 | 24 a try, then 3 | | fail: no cycle had a shooter |
| round 258's S1E, S2E, S3E | E | the seat tries | 49, 52 to 54 | | | fail: one or two copies a run |
| round 258's S1B | B, variant 5 | the seat tries | 49, 54, 54, 54 | | | pass |
| KA1 | A | `--kill-edge` with the drop limit | 31, 30, 30, 30 | 480 (the vehicle in the volume) | | pass: nothing moved; 1 of 3 cycles sat, fired and hurt; 20 times nobody put |
| KE1 | E | `--kill-edge` | 32, 30, 30, 30 | 2 and 1 | | pass: 3 of 3 |
| KB1 | B, variant 5 | `--kill-edge` | 32, 30, 30, 30 | 4 and 2 | | pass: 3 of 3 |
| KC1 | C | `--kill-edge` with the drop limit | 31, 30, 30, 30 | 0 | | pass: nothing moved (no spot); 3 of 3 |
| SE1, SE2 | E | the set-apart rule a game at a time | 49, 53, 54, 54 | | 0, 31 | fail: one copy, game 1 |
| SB1 | B, variant 5 | the same | 49, 54, 54, 54 | | 0 | pass |
| SE3 | E | the rule a window at a time | 49, 54, 54, 54 | | 22 | pass |
| SE4 | E | the same | 49, 54, 53, 54 | | 22 | fail: one copy, game 1 (5 tries in the second window) |
| SB2 | B, variant 5 | the same | 49, 54, 54, 54 | | 0 | pass |
| SE5 | E | and upright vehicles only (the final test) | 49, 52, 54, 54 | | 22 | fail: player 3's copy, both games (2 tries in the gap) |
| SM1 | M | the same | 49, 54, 54, 54 | | 0 | pass |
| SE6 | E | the same | 49, 54, 52, 54 | | 22 | fail: as SE5 |
| SB3 | B, variant 5 | the same | 49, 54, 54, 54 | | 0 | pass |
| SE7 | E | the same | 49, 54, 53, 52 | | 22 | fail: game 1, two copies (a window with no vehicle ridden; below); game 2, as SE5 |

SE7's first game had one more case. The end vehicle, which stands
tilted from the start (up 0.88), got 17 puts and no rider in the whole
game, as in round 258's last run. In the second window the other two
had been driven off, so it was the only vehicle a try could use, and
nobody got in. A window in which no vehicle is ridden counts (see
above), so two copies failed there.

So on map E the seat check passed in one run of five with the rule a
window at a time (round 258: none of four). Every seat run on maps B
and M passed, with no try set apart.

### The menu sign-in on main (round 260)

Fault 4 is fixed on main in batch 673 (the presence-name cache with its
real type, `s_presence_name_cache g_4771c8`, from round 257's held
diff). The three menu sign-in runs now pass on this branch's own link,
without a scratch tree, with the same plans and watches as round 254.
S1 signs in at 88.5 s and gets the network problems dialog at 89.6 s,
with no fault up to the time limit (188 s). S2 takes the dialog's Cancel
and reaches the title screen at 99.6 s, with no fault up to its limit
(198 s). S3 opens the troubleshooter and the program ends at its own
exit, status 0, at 105.2 s. In all three the cache's task index stays
NONE with its pointer 0, and `g_51e9c0` keeps its value. Frames took
0.21 to 0.24 s each on a quiet machine. The link has one 0x2588-byte
data object `g_4771c8` of that type, and no `g_479748`.

## The seat tries judged by the game's own seat-entry test (round 261)

Round 260 left misses on map E that no rule about places explained. The
host put player 3 in the 2.5 gap between the end vehicle and the middle
one; the copy turned to the nearer vehicle, held X and got no seat. A
rule keeping places away from other vehicles would have contradicted
map B, whose middle vehicle is entered from a place 1.75 from its
neighbour. So round 261 reads the game's own seat-entry test and judges
the table's places by it. With that, every seat run passed: 6 of 6 on
map E, and every run on maps A, B, C, K and M.

### What the game asks of a player who presses X

The player's control asks the game every tick for the best thing the
player could act on (`function_151110` 0x151110: the objects within the
unit's radius and 3.4 of it), and the press acts on that
(`function_151c90` 0x151c90). For a vehicle that is the best seat
`function_c8bb0` 0xc8bb0 finds (through `function_c8ef0` 0xc8ef0). A
seat is a candidate only when:

1. **the unit may have it at all**: a player's unit (its +0x13c set)
   none of a vehicle whose +0x134 has bit 12, and no seat whose flags
   have bit 16; a seat with bit 9 only once the vehicle has a driver;
2. **one of the seat's entry markers is in reach** (`function_c6fb0`
   0xc6fb0, which tries `function_c9040` 0xc9040 on at most four):
   - the marker is nearer the unit's eye point (`function_cafc0`
     0xcafc0) than the seat's reach (+0x98);
   - the angle between the unit's facing (+0x168) and the way to the
     marker is no more than the seat's facing limit (+0xa0);
   - the marker faces the unit: pi less the angle between the marker's
     forward and that way is no more than the seat's cone (+0x9c);
   - the unit's and the vehicle's speeds are no further apart than the
     seat's +0xa4;
3. the unit has an entry animation for the seat; and
4. **`function_c92c0` 0xc92c0 lets it in**: the seat is free; the
   weapons in the unit's two hands are right for it (flags bits 2 and
   3); the riders are right for it: a grouped seat (bit 11) with a
   partner seat (its +0x3e) needs a rider of another team in that seat
   (these are the seats a player boards by), a grouped seat with no
   partner and bit 14 needs such a rider aboard, and any other seat
   needs no such rider aboard; and for a player, the line from its point
   (`function_b9ef0` 0xb9ef0) to the vehicle's must be clear for the
   game's ray with the flags 0x80080d.

### What the first runs showed

Each copy now prints one line for each try that got no seat (and its
first three that got one), from the game's own calls made in every
frame with X down. The line says in how many frames the game's search
offered a seat, in how many the game's marker test held for a seat of
the vehicle, and in how many `function_c92c0` then refused it. It also
gives the nearest marker against its limits. The host prints, once a
game, each low vehicle's seats as the test reads them: the flags, the
reach and limits, and where the markers are in the vehicle's frame. The
test's own copy of the marker test's place part agreed with the game's
call in every frame of every run.

In the first two runs on map E (SE1 and SE2, places judged by the
markers alone), the game's search offered nothing in any of the 72 tries
that got no seat. In 66 of them the game's marker test held in every
frame with X down, but only for grouped seats, and `function_c92c0`
refused those; in 3 it held in some frames, the same way; in 3 the
player stood out of every marker's reach. The low vehicles of maps E
and B have one seat open while nobody rides them, the driver's (seat
0). The others are boarding seats, grouped with a partner. Seat 0's
reach is 1.25:

- On map E's middle vehicle and the end vehicle 1.9 from it (and on
  map B's two end vehicles, of the same kind), seat 0's marker is near
  the middle, faces back and has a cone of 1.92. It is reached from the
  sides and from behind within about 1.25 of it, so the table's places
  at 1.3 and 1.8 are out of reach.
- On map E's other end vehicle, the one beside the gap, the marker is
  0.34 behind the origin and 0.64 up, with a cone of 1.40, so it is
  reached only from behind. The place in the gap, 0.9 on its left, is
  outside that cone.

The boarding seats' markers (reach 1.5 to 3) passed from almost
anywhere, which is why judging by the markers alone refused nothing.

### What the host does now

For a seat try the host judges each place of the table by the game's
test, after the place rules of rounds 256 and 257, and passes over a
place it refuses, as it does a place in a kill volume:

- **the seats**: those the unit may have (1) and that are open while
  nobody rides the vehicle (4 without the line: no grouped seat with a
  partner, none with bit 14, and the weapon bits by the game's own
  weapon tests). A seat try only uses vehicles nobody rides;
- **the marker** (2): the eye at the place, at the height a standing
  player's eye point is above the ground (the host measures it on the
  players: 0.63 to 0.64), facing the way its copy will turn it there
  (towards the nearest vehicle a try may use, level), both at rest;
- **the line** (4): from the unit's point at the place (0.37 to 0.38
  above the ground) to the vehicle's, by the game's ray with the game's
  flags.

The host prints how many places the test refused in each try, and why
it refused the first. The place rules' totals at the end of each game
count them apart. A place from which its copy would turn to another
vehicle is refused for the facing or the cone. On map B this happened
in three of four games (its copy would turn to the middle vehicle, 1.19
away). On map E the gap place is refused for the cone, and the player
goes behind the end vehicle (1.3 back and to the side) and gets in at
its first try.

The fire's places (`--actions 4`) are not judged: its shooter takes a
gunner's seat, and its runs passed before.

### The runs (round 261)

Four copies (`--clients 3`), each reading the player's executable in
place (`HALO2_PORT_XBE`), on one POSIX link of the game source as it
is. Seat runs: two games of 70 s; fire run: one game of 100 s. "Refused"
counts the places the seat-entry test refused, game by game. "No seat"
counts the copies' tries that got no seat. "Set apart" counts round
260's tries at a vehicle no player got into in that window.

| Run | Map | The test | Checks (host, clients) | Refused | No seat | Set apart | Result |
| --- | --- | --- | --- | --- | --- | --- | --- |
| SE1 | E | markers alone | 49, 54, 52 of 54, 53 of 54 | 0, 0 | 46 | 21 | fail: two copies (boarding seats only in reach) |
| SE2 | E | markers alone | 49, 54, 54, 52 of 54 | 0, 0 | 26 | 22 | fail: one copy (the same) |
| SB1 | B, variant 5 | markers alone | 49, 54, 54, 54 | 1, 0 | 0 | 0 | pass |
| SE3 | E | the whole test | 49, 54, 54, 54 | 2, 4 | 0 | 0 | pass |
| SE4 | E | the whole test | 49, 54, 54, 54 | 2, 2 | 0 | 0 | pass |
| SB2 | B, variant 5 | the whole test | 49, 54, 54, 54 | 1, 1 | 0 | 0 | pass |
| SE5 | E | the whole test | 49, 54, 54, 54 | 2, 2 | 0 | 0 | pass |
| SE6 | E | the whole test | 49, 54, 54, 54 | 2, 2 | 0 | 0 | pass |
| SM1 | M | the whole test | 49, 54, 54, 54 | 0, 17 | 1 | 0 | pass (two players not put in one try, below) |
| SE7 | E | the whole test | 49, 54, 54, 54 | 2, 2 | 1 | 0 | pass (the left-over player's lost try, below) |
| SB3 | B, variant 5 | the whole test | 49, 54, 54, 54 | 0, 1 | 0 | 0 | pass |
| KE1 | E | `--kill-edge` fire | 32, 30, 30, 30 | | | | pass: 3 of 3 cycles fired, 2 hurt; kill volume refusals 2 and 1, as in round 260 |
| SC1 | C | the whole test | 49, 54, 54, 54 | 0, 0 | 0 | 0 | pass |
| SK1 | K | the whole test | 49, 54, 54, 54 | 2, 2 | 0 | 0 | pass |
| SA1 | A | the whole test | 49, 54, 54, 54 | 1, 1 | 0 | 0 | pass |
| SE8 | E | the whole test | 49, 54, 54, 54 | 2, 2 | 1 | 0 | pass (as SE7) |

With the whole test, every player that was put got in at its first try
in every run. The three tries with no seat were at places the host had
not given:

- In SE7 and SE8 it was the host's own player, the one left over (four
  players, three low vehicles). It stood 2.26 from the marker and held
  X while the vehicle beside it went to another player, so round 257's
  rule counted it as a lost try.
- In SM1's second game the host found no place for two players in one
  try (of the 24 places, 16 were within 2 of a player that stays and 8
  failed the seat-entry test). One of them, standing 2.67 from the
  marker, held X, and sat in its next try.

No distance rule was added, and no try was set apart for the game's
test, because the gap misses did not come back once the places were
judged. Round 260's rules stay: tries at a vehicle no player got into
in a seat window are set apart, and a vehicle on its side or back is
not used.

## The folder's tests under Wine, and the seat runs on the other maps (round 262)

Round 262 ran every test of this folder as a Windows program under
Wine, on round 261's code with main merged. It then made seat runs
(`--actions 3`, four machines, two games of 70 s) on the multiplayer
maps that round 261's seat runs had not used: map Q, the one map with
vehicles left, and maps J, N, P, R and S, which have none. It also made
Windows and mixed seat runs on maps B, E and Q. Every run passed.

### The folder's tests as Windows programs

| Test | Result |
| --- | --- |
| `build_test.py --windows --wine` (msvcrt) | 103 + 286 in 3 runs of 4 before the change below; the fourth failed 1 check. 103 + 286 in 6 runs of 6 after it |
| the same with ucrtbase | 103 + 286 |
| `system_link_test.py --windows` (msvcrt, then ucrtbase) | pass: 8, 13, 7, 11 and 20 checks (the host, the client, the lone client, and the join's host and client) |
| `system_link_test.py --mixed` | pass, the same checks |
| `online_service_test.py --windows` (msvcrt, then ucrtbase) | 66 of 66 |

The one failure was the native test's check "send to a closed
connection fails". The test closes a connection's far end and sends one
byte until a send fails, at most 50 times. Between sends it waited for
the socket to become readable, meaning to pause 20 ms. But from the end
of the stream on the socket is always readable, so the 50 sends went
out back to back. On a POSIX host the far end's reset has come back by
the second send. Under Wine, in one run of four, it came back after the
fiftieth. Now each try is a real pause apart (the test host's pause:
20 ms, at most 100 tries, so 2 s). What the check asks is unchanged: the
send fails with an error other than "try again", and the program goes
on.

### The stand-in for stop 5 is retired

The game source now makes the registration that fills `g_484b38`
itself (inside its `#if GAME_BUILD` block; on main since 2026-12-16), and
`port/link.py` leaves its stand-in out with that reason. The game test
still asked for it, then printed a note that the image had none and
that the map's first tick would stop. The first run of this round
passed all the same. The script now asks for no stand-in and prints no
such note. `--no-stand-in` is still accepted, so older command lines run,
and does nothing.

### Map Q's vehicles

Map Q has two vehicles, each with one seat, a gunner's (flags 0x18):
reach 1.00, facing limit 1.05, cone 1.57, and one entry marker at the
middle, 0.5 up, facing back. Variant 4 has the same two. Of the table's
places, those 0.9 to the side pass the game's test, but close to its
limits: the marker is 0.98 from the eye and the cone is 1.55. Every
player put there sat at its first try. The places 1.3 away are refused
(1.32 from the eye).

### The runs (round 262)

Four copies, the player's executable read in place, one link
(POSIX and Windows) of the game source as it is, with no stand-in.
"Refused" counts the places the seat-entry test refused in each game.
"No seat" counts the copies' tries that got no seat. Seat runs: two
games of 70 s. Fire run: one game of 100 s.

| Run | Map | Copies | Checks (host, clients) | Refused | No seat | Result |
| --- | --- | --- | --- | --- | --- | --- |
| SQ1 | Q | POSIX | 49, 54, 54, 54 | 0, 1 | 1 (lost) | pass |
| WE1 | E | Windows | 49, 54, 54, 54 | 2, 2 | 0 | pass |
| WQ1 | Q | Windows | 49, 54, 54, 54 | 0, 2 | 1 (lost) | pass |
| SQ2 | Q | POSIX | 49, 54, 54, 54 | 0, 0 | 1 (lost) | pass |
| XE1 | E | Windows host | 49, 54, 54, 54 | | | pass |
| XQ1 | Q | Windows clients | 49, 54, 54, 54 | 0, 0 | 1 (lost) | pass |
| WB1 | B, variant 5 | Windows | 49, 54, 54, 54 | 1, 6 | 0 | pass |
| WKE1 | E | Windows, `--kill-edge` fire | 32, 30, 30, 30 | | | pass: 3 of 3 cycles fired, 2 hurt; kill volume refusals 2 beside, 1 way, as on POSIX |
| WU1 | Q | Windows, ucrtbase | 49, 54, 54, 54 | 0, 2 | 0 | pass |
| SQ3 | Q, variant 4 | POSIX | 49, 54, 54, 54 | 0, 1 | 0 | pass |
| WV1 | A | Windows, `--voice`, 2 clients | 82, 76, 76 | | | pass |
| WL1 | A | Windows, `--late`, 2 clients | 31, 30, 18 | | | pass |
| SJ1, SN1, SP1, SR1, SS1 | J, N, P, R, S | POSIX | 47, 52, 52, 52 each | | | pass: no vehicle, so no seat try |
| XE2 | E | Windows host | 49, 54, 54, 54 | 2, 2 | 0 | pass |
| XE3 | E | Windows clients | 49, 54, 54, 54 | 6, 2 | 1 | pass |

"Lost" is round 257's lost try. The copy's player stood where the host
had not put it (the one left over: four players, two vehicles) and held
X, while the vehicle went to another player. XE3's try with no seat was
at such a place too (2.06 from the marker, reach 1.25), in the game in
which the host found no place for one player: of the 24 places, 22 stood
within 2 of a player that stays and 2 failed the seat-entry test. XE1's
copy outputs were overwritten before they were kept, so only its checks
are known; XE2 is the same run again. On maps J, N, P, R and S the host
makes two fewer checks, because they are about vehicles.

## The host threads' stacks, and the menu runs as Windows programs (round 263)

Round 263 did the two things round 262 left: the threads this folder
starts itself now ask the runtime for their stack for a fault's report,
and `menu_run.py` runs its copies as Windows programs under Wine, from
the title to a sign-in, to a lobby and a join, and into a system link
game.

### The threads this folder starts

On Linux a fault on a thread whose stack is used up runs no handler,
unless the thread has an alternate signal stack: the process ends with
status 139 and nothing written. The runtime gives one to the main thread
and to every thread it starts itself, and its `port_host_fault_stack`
(`port/runtime/host_faults.h`) gives one to a host thread that calls it.
This folder starts three threads of its own, and each now makes that call
first of all:

| Thread | File | Before | Now |
| --- | --- | --- | --- |
| the microphone's (the host's sound recorded) | `voice_sound.c` | no alternate stack; a stack overflow ends the run with status 139 and no line | 64 KB; the runtime's line, then the fault's own end |
| the earpiece's (the host's sound played) | `voice_sound.c` | the same | the same |
| the menu pad's | `menu_pad.c` | the same | the same |

On Windows the call does nothing: the host layer's thread start keeps
room on each thread's own stack for the start-up's crash report, and the
call says whether the program has that start-up.

`voice_sound.c` now refers to a name of the runtime's, so a program that
links it links the runtime's file with that call: the whole game always
did, and `build_test.py --native` now links the runtime's fix-up file
into its two programs on a POSIX host (on Windows they had the host
layer already).

How it is tested:

- **The native test** (one more check, 287): on a POSIX host the test's
  stand-in for the sound library is called on the headset's own threads,
  so at each stream's first block it writes the alternate signal stack
  its calling thread has. The test reads both lines: 65,536 bytes each.
  With the file as it was before this round the check fails (0 bytes
  each). On Windows the check is the runtime call's own answer.
- **A real stack overflow** (`build_test.py --native`, two more runs): the
  stand-in runs the recording stream's thread's stack out, then the
  playing stream's. Each run must write the runtime's line once ("port
  runtime: stack overflow on thread N (not the main thread) ...", the
  thread's 8,192 KB stack, the address 596 bytes below it) and then end
  by the fault. With the file as it was, and with
  `HALO2_PORT_FAULT_STACK=0`, the same runs end with status 139 and no
  line.
- **The menu pad's thread**, in a scratch program (the pad's file, the
  runtime's fix-up file and a stand-in for the gamepad slots): 65,536
  bytes, and a stack overflow there gets the runtime's line; with the
  file as it was, 0 bytes and no line.
- **In the whole game** (`system_link_game_test.py --host-sound` on a
  POSIX host): each copy's headset threads' lines are read too, and a
  headset thread without the stack fails the run. (The sound output's
  thread, the sound device's own, had none then; it has since round 264
  and is judged the same way: next section.)

The test's own stand-in library keeps one thread without the call: on
Windows its wave devices have a thread each, in a library of its own
that links no start-up. It is a test's thread, and it only marks blocks
as done.

### The menu runs as Windows programs

`menu_run.py --windows` runs every copy as the tag's Windows image under
Wine (`port/link.py --windows` builds it beside the run image), and
`--windows-copy NAME` only the named copies, the rest as POSIX programs.
What the runner does differently for a Windows copy:

- **Names.** A Windows image has no symbols of its own; the linker's map
  file beside it has them. The runner reads the publics and the static
  symbols from it (the window manager, the screens' tables of virtual
  functions, the pad's count of reads, every function for the calls'
  names), with a C name's leading underscore taken off. The two images
  give the same picture: 85 screen tables, a window manager of 0x1268
  bytes, 21,612 code symbols.
- **One code for several functions.** The Windows linker folds functions
  with the same code into one: 305 addresses have more than one name (up
  to 69). A place there is named by the first of its names in the
  alphabet, and says how many it has ("one code for 3 functions").
- **Memory.** Wine runs the program in the process the runner started,
  with the image mapped where the map file says (0x400000 here). The
  runner finds the image's mapping in that process and reads the copy's
  memory there, as it reads a POSIX copy's.
- **Files.** Every setting that names a file or folder (the drives, the
  frame file, the pad or script file) is given as a path on Wine's drive
  Z:. The standard error goes to a file, which the runner follows.
- **The end.** No Windows copy is signalled or stopped. At the time limit
  the port's Windows start-up ends the copy (its own time limit, set to
  the run's), and says where the main thread was. When a run ends before
  that (every plan done, `--end-after-join`, `--until-cached`, a signal
  to the runner), the runner adds the line `end` to the copy's pad file,
  and `menu_pad.c` ends the program through the runtime's own interrupt,
  as Ctrl+C would. A copy with a gamepad script of fixed times has no pad
  file and runs to its limit. A copy still running 60 s past its limit
  is left alone, with its drives kept.

### The runs (round 263)

One link for both kinds (`port/link.py --compiler clang --online-native
--windows`, 81 s), software graphics, the loopback network, one run at a
time. Times are seconds from the run's start.

| Run | Copies | Plan | What it showed | How the copies ended |
| --- | --- | --- | --- | --- |
| P1 | one, POSIX | sign in with a port account | 8 of 8 steps; the sign-in task at 88.6, the network problems dialog at 89.6; 0.22 s a frame | the time limit's signal (status 5) |
| W1 | one, Windows | the same | 8 of 8 steps; 88.5 and 89.5; the same 12 screen changes and the same 17 online service calls from the same game functions; 0.27 s a frame | the pad's `end` line when the plan was done: status 58, the low byte of the interrupt's status |
| W1b | one, Windows | the same, run again with the runner as it is at the round's end | 8 of 8 steps; the sign-in task at 87.5, the dialog at 88.5 (a second sooner; 11 screen changes seen, since two fell within one look); the same 17 online service calls; a folded function's place says "one code for 3 functions"; 0.27 s a frame | the pad's `end` line, status 58 |
| W2 | one, Windows | the same, with a 50 s limit | 3 of 8 steps (the main menu at 46.2) | the start-up's own time limit at 50 s: status 5, the main thread's place named from the map |
| W5 | one, Windows | a gamepad script of fixed times (two taps) | both taps made (12.0 and 22.0), the screens followed | no pad file, so it ran to its limit: the start-up's time limit at 40 s, status 5 |
| W3 | two, Windows | a system link host and a join | the host's lobby at 107.2; the client joined at its first press, at 137.5; 0.14 and 0.13 s a frame (0.09 over the join) | the pad's `end` line 20 s after the join, both |
| P3 | two, POSIX | the same | the lobby at 105.2; joined at 136.5; 0.11 and 0.10 s a frame (0.07 and 0.08 over the join) | the time limit's signal |
| W4 | one, Windows, the other C library | sign in, then the dialog's Cancel | 9 of 9 steps; the dialog at 89.5, the title screen again at 100.6; 0.24 s a frame | the pad's `end` line |
| X1 | a Windows host, a POSIX client | a system link host and a join | the lobby at 106.2; the POSIX client joined the Windows host at 137.5 | the host by the `end` line, the client by the signal |
| X2 | a POSIX host, a Windows client | the same | the lobby at 106.3; the Windows client joined the POSIX host at 137.6 | the host by the signal, the client by the `end` line |
| X3 | one Windows, one POSIX | the online menu, with a 45 s limit | 3 of 7 steps each when the limit came; 0.29 and 0.24 s a frame | both at the time limit, status 5: the Windows copy by the start-up's own limit, the POSIX copy by the signal |
| WC | one, Windows, a new drive | a system link lobby, until the cache holds slots 0 to 3 (the drives kept) | the main menu's map at 3.0, map G at 89.6, map H at 156.8, the lobby's map J at 165.9; the lobby at 104.6; 0.13 s a frame | the pad's `end` line when the fourth slot was held, at 166 s |
| WG | two, Windows, each with the whole of WC's drives | the host starts the game after the join | 2 of 11 and 2 of 10 steps: the drives brought WC's profile, so the title showed the list of profiles, which the plans (written for a new drive) do not take; nothing of the Windows kind | both at the start-up's time limit at 600 s, status 5 |
| WG2 | two, Windows, each with WC's four slots and its preferences file | the same | 11 of 11 and 10 of 10 steps; the lobby at 103.2; the client joined at its first press, at 134.5; the host's start at 165.7; **both copies in map J from 176.8 to the end at 262** (the scenario's type 1), the game time at 1128 ticks on the host and 1753 on the client by then; no fault line; 0.12 and 0.10 s a frame | the pad's `end` line, both |
| XG | a Windows host, a POSIX client, the same files | the same | the lobby at 104.3; joined at 135.5; both in map J from 177.9 to the end at 263; 1554 and 1356 ticks; no fault line | the host by the `end` line, the client by the signal |
| PG | two, POSIX, the same files | the same | the lobby at 102.3; joined at 133.6; in map J from 175.9 and 176.9 to the end at 260; 1104 and 1092 ticks; no fault line | the time limit's signal |

In the four join runs each copy made the same six online service calls
from the same game functions, whichever kind it was. A Windows copy's
frames took about a fifth longer than a POSIX copy's on the same
machine. No Wine process was signalled or stopped in any run: every
Windows copy ended itself, within a second of the `end` line or at its
own time limit.

**A game from the menus** (runs WC to PG; the forms are round 246's, and
the three game runs name the player's executable, read in place, for the
physics start-up values as the game test does). A Windows copy fills its
map cache through the host layer's files as a POSIX copy does: the four
slots a system link game needs were held 166 s from a new drive, on a
machine with little load (round 246's run took 1944 s at a load of 70 to
100). The slots are plain files, the same for both kinds: run PG's POSIX
copies and run XG's POSIX client started from the slots the Windows copy
wrote. From them, two Windows copies went from the title into a system
link game in under three minutes and played on to the plans' end, with
the game time going in both; so did the mixed pair. The tick counts
differ from copy to copy and run to run (13 to 21 a second) with the
machine's load, which was 12 to 16 in these runs.

### What is left

- A real Windows machine: Wine's sockets do not send the "datagram not
  delivered" notice, so that path is still unproven.
- A plan for a drive that already has a profile (the title's list of
  profiles): the plans were written for a new drive, so a run seeded with
  a copy's whole drives waited there (run WG). Done in round 264 (next
  section).

## Runs from kept drives: the title's list of profiles, and the sound output's thread (round 264)

Round 264 did the two things round 263 left: it read the sound output's
thread's stack again on main's link, and it gave the menu plans a step
for the title's list of profiles, so that a run can start from the whole
drives another run kept.

### The sound output's thread

Round 263's game test told the alternate signal stack of the sound
output's thread beside the headset's two, and on that round's base it
had none (0 bytes in every copy). With main merged, the link gives every
thread the port's code starts the runtime's stack for a fault's report,
and the sound device's own two files ask for it as well. The same run
(`system_link_game_test.py --host-sound`, a POSIX host, two clients, one
game on map A) now reads 65,536 bytes for the sound output's thread in
all three copies, beside 65,536 for each headset thread. Since the
thread has it, the test judges it: a sound output thread with less
fails the run, as a headset thread does. The control is the same run
with `HALO2_PORT_FAULT_STACK=0`: every thread reads 0 bytes and the run
fails, the copy with no headset by the new judgment alone ("the sound
output's thread with none"). (On Windows the host layer's thread start
keeps the room on each thread's own stack, so there is no line to
read.)

### What the game does with the list

Read from the game's matched code:

- The list is filled and then given its focus each time it is shown
  (`c_list_24a64d::v1`, 0x249fa3).
- **The items** (`function_24a190`, 0x24a190). First "create new
  profile", an item with no profile behind it, left out only while a
  session is not ready. Then each profile file of the drive that no
  other gamepad's slot has in use.
- **The focus** (`function_249fcc`, 0x249fcc). The global preferences
  keep the name of the profile each gamepad took last (`function_120df0`,
  0x120df0, writes it at every choice). The list looks that name up
  among the drive's profiles (`function_120e20`, 0x120e20) and puts the
  focus on the one it finds. With no such profile the focus stays on
  the first item.
- **A on "create new profile"** (`c_list_24a64d::function_24a30e`,
  0x24a30e): the game takes the next free name of its own
  (`function_148c3e`, 0x148c3e), opens the name screen with it, and the
  list leaves. START on the name screen takes the name; B goes back to
  the title, and no profile is made.
- **A on a saved profile**: the game loads it, gives it to the gamepad's
  slot, writes its name into the preferences and signs the slot in
  locally; no name is asked and no online service call is made. A
  profile that does not load gets a dialog instead.
- Either way the "sign in to Xbox Live" list follows, with the account
  list call, as on a new drive.

### What decides the focus, measured

| The copy's drives at the start | The list | The focus | What A does | Runs |
| --- | --- | --- | --- | --- |
| a new drive | "create new profile" alone | on it | the name screen | C1, C2, C3, N1, N6 |
| the whole of a kept drive (the profile in `u/`, `z/preferences.dat`, the cache slots) | "create new profile", then the saved profile | on the saved profile | takes it, no name asked | KG, K2, K3, WKG, XKG, S1, S2, KG2, WKG2, KG3, KG4, K5 |
| the profile and the preferences, no cache slots | the same | on the saved profile | takes it | N4 |
| the profile without the preferences | the same | on "create new profile" | the name screen | N3, E2, N5, WN5, N7, N5b |
| the cache slots and the preferences without the profile (round 246's form) | "create new profile" alone | on it | the name screen | round 263's WG2, XG, PG |

So the focus follows the preferences file, not the profile alone. Two
runs with gamepad scripts of fixed times filled in the rest. In E1 (a
new drive) B on the name screen brought the title back alone. In E2
(the profile without the preferences) one move down and A took the
saved profile with no name asked: it is the item under "create new
profile".

### The plans' profile step

Every plan now passes the title's list with one step (`("profile",)` in
`menu_run.py`, in place of the two presses written for a new drive):

- It presses A on the item in focus and reads what follows. The name
  screen means a new profile: START takes the name the game offers. No
  name screen and the list gone means a saved profile was taken. The
  plan goes on from the screen after it in both cases.
- `--profile any` (the default) takes either. `--profile new` stops the
  plan when a saved profile was taken. `--profile kept` wants a saved
  one: when the name screen follows and the drive had a saved profile
  at the start, the step presses B (the title again, no name taken),
  START, and then one move down and A as one tap of the two; when the
  drive had none, the plan stops at the name screen.
- The runner counts the saved profiles on each copy's `u:` drive before
  the copy starts (the runtime keeps each save as a folder with its
  display name beside the game's files), and the summary has a line for
  each copy: `profile: a saved profile of the drive, taken from the
  title's list with no name asked, at 28.3 s; the drive had 1 saved at
  the start`.
- A plan that stops before its end now reads `plan: stopped at step 2
  of 9 (1 done)` in the summary; it read "9 of 9 steps done" before.

A kept drive stays as it was: after a run from C1's drives (K2) the
drive held the same one profile, and a run from K2's drives (K3) took it
again the same way. After the `--profile kept` detour (N7, drives kept)
the drive still held its one profile, byte for byte the seed's. A game
leaves it alone as well: after KG3 (a game from C1's drives, ended in
the map at the time limit) each copy's profile and preferences files
were the seed's bytes, and KG4, each copy from its own KG3 drives, went
into the game again step for step.

### The runs (round 264)

One link for both kinds (`port/link.py --compiler clang --online-native
--windows`, 81 s, no name missing), software graphics, the loopback
network, one run at a time. Times are seconds from the run's start. The
seven game runs name the player's executable for the physics start-up
values, read in place, as the game test does. The runs up to S1 were
made while the step was being written. From S2 on the step is the
finished one, and the last four (C3, K5, N2c, N5b) are on the runner's
file as it is at the round's end: after KG4 one more change went in,
which asks for a dialog before the list's leaving is read as a profile
taken.

| Run | Copies | Drives at the start | Plan | What it showed |
| --- | --- | --- | --- | --- |
| C1 | one, POSIX | new | a system link lobby, until the cache holds slots 0 to 3; drives kept | the name screen at 22.1, a new profile; the lobby at 101.6; the four slots held at 105; 0.05 s a frame |
| KG | two, POSIX | each the whole of C1's | the host starts the game after the join | both took the saved profile (the list at 10.1, A at 19.2, the account list at 20.2, no name screen); the lobby at 91.4; joined at the first press, 122.7; the host's start at 154.1; **both in map J from 165.2 to the end at 250**, 2562 ticks each (30 a second); no fault line; 10 of 10 and 9 of 9 steps |
| WKG | two, Windows | the same | the same (round 263's run WG, which waited at the list) | the same steps: the lobby at 91.2, joined at 122.5, in map J from 165.9 to the end at 250, 2506 and 2504 ticks; each ended itself at the pad's `end` line; 0.07 s a frame |
| XKG | a Windows host, a POSIX client | the same | the same | the lobby at 91.3, joined at 122.7, in map J from 166.1 to the end, 2530 and 2531 ticks |
| K2 | one, POSIX | the whole of C1's; drives kept | `--profile kept`, a lobby | the saved profile at 28.2; the lobby at 90.6; one saved profile on the drive afterwards |
| K3 | one, POSIX | the whole of K2's | the same | the same, at 28.1 |
| E1 | one, POSIX | new | a gamepad script of fixed times: START, A, then B on the name screen | the name screen at 23.1; after B the title alone again, at 35.1 |
| E2 | one, POSIX | C1's profile alone | a gamepad script: START, one move down, A | the account list at 28.1, no name screen: the saved profile is the item under the first |
| N1, N6 | one, POSIX | new | `--profile kept` | the name screen at 22; the plan stops at step 2, no name taken (the drive has no saved profile) |
| N2 | one, POSIX | the whole of C1's | `--profile new` | the saved profile was taken at 28.2; the plan stops at step 2 |
| N3 | one, POSIX | C1's profile alone | `--profile kept`, before the detour was written | the name screen: the plan stopped at step 2 (N5 is the same run with the detour) |
| N4 | one, POSIX | C1's profile and preferences | `--profile kept` | the saved profile at 30.1 |
| N5 | one, POSIX | C1's profile alone | `--profile kept` | the name screen at 22; B at 30.1, START at 39.2, down and A at 48.2; the saved profile taken at 57.3; the lobby at 119.7 |
| WN5 | one, Windows | the same | the same | the same presses at the same times; the lobby at 119.7 |
| N7 | one, POSIX | the same; drives kept | the same | the same; one profile on the drive afterwards, the seed's own bytes |
| S1 | one, POSIX | the whole of C1's; drives kept | sign in with a port account | the saved profile at 28.2; the sign-in task at 73.5, the network problems dialog at 74.5; 17 online service calls, the ones a new drive's run makes (round 263's P1) |
| S2 | one, POSIX | the whole of S1's | the same | the same screens at the same times and the same 17 calls from the same game functions |
| C2 | one, POSIX | new | `--profile new`, a lobby, until the cache holds slots 0 to 3 | C1 again: the name screen at 22.1, the lobby at 101.6, the four slots at 105 |
| N2b | one, POSIX | the whole of C1's | `--profile new` | N2 again; the summary reads "plan: stopped at step 2 of 9 (1 done)" |
| KG2 | two, POSIX | each the whole of C1's | `--profile kept`, the host starts the game after the join | KG again: the lobby at 91.4, joined at 122.7, the host's start at 154.0, both in map J from 165.1 to the end at 250, 2548 and 2547 ticks; no fault line |
| WKG2 | two, Windows | the same | the same | WKG again: the lobby at 91.3, joined at 122.6, in map J from 166.0 to the end, 2521 ticks each; each ended itself at the `end` line |
| KG3 | two, POSIX | each the whole of C1's; drives kept | the same, a shorter last wait | in map J from 165.2 to the end at 220, 1657 and 1655 ticks; each drive afterwards: one profile and the preferences, the seed's bytes |
| KG4 | two, POSIX | each copy its own KG3 drives | the same | the lobby at 91.3, joined at 122.7, in map J from 165.1 to the end at 220, 1651 and 1650 ticks; no fault line |
| C3 | one, POSIX | new; drives kept | a lobby, until the cache holds slots 0 to 3 | C1 again: the name screen at 22.1, the lobby at 101.6, the four slots at 105 |
| K5 | one, POSIX | the whole of C3's | `--profile kept`, a lobby | the saved profile at 28.1; the lobby at 90.6 |
| N2c | one, POSIX | the whole of C3's | `--profile new` | the saved profile taken at 28.1; the plan stopped at step 2 |
| N5b | one, POSIX | C3's profile alone | `--profile kept` | N5 again: B at 30.1, START at 39.2, down and A at 48.2, the saved profile at 57.3, the lobby at 119.7 |

Against round 263 the same forms are quicker with main's graphics work:
a menu frame took 0.04 to 0.08 s in a POSIX copy and 0.07 to 0.09 s in
a Windows copy (0.10 to 0.27 then), a POSIX copy filled the cache from a
new drive in 105 s (a Windows copy in 166 s then), and the game time
went at the game's own 30 ticks a second in both copies of every game
run (13 to 21 then).

**The sign-in from kept drives.** A profile that has signed in with an
account could bring that account back at the title. It does not here:
the port's sign-in ends in the network problems dialog (no service
answers), and such a sign-in writes nothing to the drive. After S1 the
profile file and the preferences file were byte for byte the seed's,
and S2 from S1's drives was S1 again.

### What is left

- A real Windows machine: Wine's sockets do not send the "datagram not
  delivered" notice, so that path is still unproven.
- A drive with several saved profiles: the step takes the one in focus,
  or with `--profile kept` after the name screen the first one. Taking
  a profile by its name needs the list's items and focus read from the
  copy's memory.
- A saved profile that remembers an account: not reached while no
  sign-in ends connected.

## Profiles by name, and a profile that remembers an account (round 265)

Round 265 took the two items round 264 left for profiles: taking a saved
profile by its name on a drive with several, with the title's list read
from the copy's memory, and a saved profile that remembers an account,
as far as this host can take it.

### The list in a copy's memory

`menu_run.py`'s `ProfileList` reads the title's list of profiles
(`c_profile_mode_screen`) the way the game keeps it. The offsets are
those of the matched classes as the port's clang lays them out
(Microsoft's layout, which is the console's), measured with `offsetof`
through `port/probe.py`'s clang command:

| What | Where |
| --- | --- |
| the list (`c_unknown_249fa3`) | the screen object + 0x614 (after `c_screen_with_menu`) |
| its item widgets, in order | the list's `child` (+0x14), then each item's `next` (+0x18) |
| an item's datum in the list's pool | the item + 0x70 (NONE for an item not in use) |
| the pool (`s_record_pool`) | the list + 0x70; a datum's size at +0x24, the data at +0x44, the count in use at +0x3c |
| a datum's profile | the datum + 4: a profile's file index, NONE for "create new profile" |
| the shown items' profiles | the list + 0x2a8: four entries of 0x248 bytes (`c_list_24a64d::v24` fills them), each with its file index, the name at +0xc (32 wide characters) and the account the profile remembers at +0x4c |
| the focus | the item that is the focus of one of the window manager's windows, or holds it (`is_in_window`: a window's `focus`, +0x34, and that widget's parents) |

What the reads showed:

- **The game's own profile.** Every list, a new drive's too, has a
  profile named "Default" that is no file of the drive: its file index
  has bit 21 set, a cached location (`function_215900` adds the cached
  ones to the list the title asks for). A run can take it like any
  other (N3: the gamepad's slot then holds "Default").
- **The order.** `function_215900` sorts the list with
  `function_2163d0`: the drive's profiles by their file index, whose low
  part is the profile's place in the drive's list of saves, then the
  cached ones. So the order of a drive's profiles is the host's order of
  the save folders. The same drive gave Halo0002 before Halo0001 in a
  POSIX copy (N1: the directory's own order) and Halo0001 before Halo0002
  in a Windows copy (WN1: Wine's order). A plan that must take one
  profile names it; a count of moves would not hold on both hosts.
- **The focus** starts on the profile the global preferences name for
  the gamepad (round 264), as the reads show directly: on "create new
  profile" when the drive's preferences name none (P2, N1), and on
  Halo0001 in every run from SC1's and S1's drives, whose last choice
  it was (A0 to A3, AL1, NW1, WA2, WN2, G2, G3). When the game writes
  the preferences is below.

### The step, by name

The plans' profile step (`("profile",)`) now reads the list each time
it acts, picks the item it wants, and taps the dpad one move at a time,
reading the focus again after each before the next; A goes only with
the focus on the item wanted. A move that the focus does not follow
within 6 s is tapped again, and the plan stops after 8 such taps, or
after twice the list's length in moves.

- `--profile-name [COPY=]NAME` takes the saved profile of that name (for
  every copy, or for one). No item of that name: the plan stops, and its
  note lists the items (N4).
- `--profile new` moves to "create new profile" (NW1: two moves up from
  Halo0001, the name screen, a third profile beside the two).
- `--profile kept` moves to the first of the drive's own profiles when
  the focus is not on one; the cached "Default" does not count, so on a
  new drive the plan still stops (KP2).
- `--profile any` (the default) takes the item in focus, as before.
- Without a list read (a copy whose memory cannot be read), the step
  does what round 264's did.

The summary has the list as read each time the step acted, for example
`1 create new profile; 2 Halo0002 (file 515899392) [focus]; 3 Halo0001
(file 515899648); 4 Default (the game's own, cached 517996544)`, and the
profile line names the profile taken and the moves made. The by-name
runs with a watch (N1, WN1, N3, K1, WN2) were checked from the game's
side as well: `--watch 'g_54e8e0+0x20c:4'` and
`--watch 'g_54e8e0+0x218:0x40'` (gamepad 0's slot profile: its file
index and its name) changed to the named profile's at the A.

Two plans were added for these runs: `main-menu` (the title, the list,
"don't sign in", and the main menu) and `title-profile` (the title and
the list, then 60 s of whatever the game opens).

### When the game writes its preferences

The global preferences (each gamepad's last profile, and the record of
the map cache's slots) reach the drive only from the main loop's
`function_121120`, and only while `g_510819` is set; the menus set it
when a main menu item is chosen (`c_main_menu_list::handle_item`). A run
that stops at the main menu without choosing (P1, P2, K1) leaves the
preferences file the game wrote at its start. A later run from such
drives then starts with the focus on "create new profile", and the
game copies the cache's slots again: G1's copies, from K1's drives with
slots 0 and 1 finished, finished them again at 97 and 220 s (round 246
saw the same with no preferences file at all). A seed for later runs must choose a main
menu item before it ends; SC1 (the Xbox Live item) did, and every run
from its drives started with the focus on its last profile.

### A profile that remembers an account

What the game does (read from the matched source):

- **Remembering.** When a sign-in ends connected,
  `s_player_slot_profile::task_succeeded` calls `function_190001`, which
  writes the account's gamertag into the profile's settings at +0x48
  (16 bytes) and, at the menus, saves the profile to its file
  (`player_slot_change_profile` -> `player_slot_store_profile`). A local
  sign-in writes an empty name there.
- **Using it.** The title opens the list for the online service when
  the transport has started (`function_1905bf`, `function_8d7c0`), as it
  has in every run here. A on a saved profile then asks
  `function_24ab0c` for the account the profile remembers. That looks
  only when the console's automatic sign-in is on (`function_24aae8`:
  the console's setting for it gives 1; on the port,
  `HALO2_PORT_AUTO_LOGON=1`), and then finds the account by its gamertag
  in the account list. Found, the
  gamepad's slot takes it and signs in to the service at once, with no
  list of accounts; not found, the list of accounts follows as for a
  profile that remembers none. While the automatic sign-in is on, the
  list's text also shows the account after the profile's name
  (`function_24a691`): run AL1's last picture reads "Create New Profile,
  Halo0002, Halo0001 (PortPlayer), Default", the focus on the third, the
  same order and focus as the read from memory.

**Making one needs a sign-in that ends connected**, and no sign-in in
the repository ends so (the native sign-in task ends in status 4: no
service answers). Run SC1 used a scratch tree outside the repository's
files, as round 248 did, with three answers no service gives here: the
task ends in status 1 (connected) after 1 s, the logged-on users call
gives the account at gamepad 0's place, and the service information
call gives S_OK (the service probe ends with round 249's answer). From
P2's drives, Halo0001 taken by name, the Xbox Live item and the account
PortPlayer: `task_succeeded` at 81.3 s, and within 2 s the profile's
file on the drive was rewritten with "PortPlayer" at byte 0x48; the
seed's file has zeros there. That drive is the seed of the runs below.

**From that drive, on the repository's own image** (A runs; the
account and the automatic sign-in as each row says):

| Run | Automatic sign-in | Accounts | What followed A on Halo0001 |
| --- | --- | --- | --- |
| A1, A2 (POSIX), WA2 (Windows) | on | PortPlayer | the list read "Halo0001 (..., remembers the account PortPlayer) [focus]"; the account list call from `function_24ab0c`, then the sign-in call from `sign_in_live` <- `sign_in` <- `function_24a30e`, with no list of accounts: the online task screen, then the network problems dialog of a sign-in that fails (status 4) |
| A0 | off | PortPlayer | the list of accounts, as for any profile |
| A3 | on | none | the list of accounts: the remembered account is not on this machine |

So on this host a profile that remembers an account goes as far as the
sign-in that the service does not answer, and the step reads that case
as a profile taken and signed in at once (the online task screen after
A). With the scratch answers the same start goes through: SC2 (the
scratch image, A2's settings) signed in connected and reached the main
menu with the signed-in overlay (`c_screen_45bcd0`) at 23.3 s, with no
list of accounts and no "press A to continue" screen.

### The runs (round 265)

One link of the repository's files (`port/link.py --tag l14r265
--compiler clang --online-native --windows`, 135 s, 0 names missing in
the run image and both Windows images) and one of the scratch tree (POSIX
only, 0 names missing). One copy each unless the row says two; times are
seconds from each run's start.

| Run | Image | Drives at the start | Asked | What it showed |
| --- | --- | --- | --- | --- |
| P1 | repository | new | plan `main-menu` | the list: "create new profile" [focus], "Default" (cached); the name screen; Halo0001 made |
| P2 | repository | P1's | `--profile new` | create new [focus], Halo0001, Default; Halo0002 made |
| N1 | repository | P2's | `--profile-name Halo0002` | create new [focus], Halo0002, Halo0001, Default; one move, A; the slot: Halo0002 |
| WN1 | repository, Windows | P2's | `--profile-name Halo0001` | create new [focus], Halo0001, Halo0002, Default (Wine's order); one move, A; the slot: Halo0001 |
| N3 | repository | P2's | `--profile-name Default` | three moves, A; the slot: "Default", the cached file index |
| N4 | repository | P2's | `--profile-name Nobody` | the plan stopped at the list: no item of that name |
| K1 | repository | P2's | `--profile-name Halo0001`, a long stay at the main menu | two moves; cache slots 2, 0 and 1 finished (slot 3 waits for a lobby); the preferences file not rewritten |
| SC1 | scratch | P2's | `--profile-name Halo0001`, sign in with PortPlayer | connected; the profile file holds PortPlayer at 0x48 |
| A1 | repository | SC1's | automatic sign-in on, PortPlayer | the sign-in at once, then the network problems dialog; the step (then) stopped there |
| A2 | repository | SC1's | the same, on the step that reads this case | the same; the plan went on |
| WA2 | repository, Windows | SC1's | A2's settings | the same as A2: the sign-in at once, the network problems dialog |
| A0 | repository | SC1's | automatic sign-in off | the list of accounts |
| A3 | repository | SC1's | automatic sign-in on, no accounts | the list of accounts |
| SC2 | scratch | SC1's | A2's settings | connected at once; the main menu at 23.3 s |
| AL1 | repository | SC1's | automatic sign-in on, `--profile-name Nobody` (the plan stops at the list) | the list's picture: "Halo0001 (PortPlayer)" in focus |
| NW1 | repository | SC1's | `--profile new` | two moves up from Halo0001; a third profile made |
| KP1 | repository | P2's | `--profile kept` | one move down to the drive's first profile (Halo0002) |
| KP2 | repository | new | `--profile kept` | the plan stopped: no profile of the drive ("Default" does not count) |
| G1 | repository, two copies | each K1's | `--profile-name host=Halo0002 --profile-name client=Halo0001`, a system link game | each took its own profile by name (one move and two); the client joined the host's lobby at 132.2; the host started the game at 163.8, and the start waited for the map: K1's preferences file had no record of the cache, so both copies were copying their slots again |
| S1 | repository | P2's | `--profile-name Halo0001`, a system link lobby until the cache holds slots 0 to 3; drives kept | two moves; the main menu's choice wrote the preferences; the four slots held at 223.9 |
| G2 | repository, two copies | each S1's | G1's names and plans, without the player's executable named for the loader | both took their profiles (host one move up from Halo0001, the preferences' focus; client none); joined at 123.9; the host stopped in the map at 166.2 in the physics library's solver, which needs the start-up values the loader reads from the executable (the game test names it; round 264's game runs did) |
| WN2 | repository, Windows | S1's | `--profile-name Halo0002` | create new, Halo0001 [focus], Halo0002, Default (Wine's order; the POSIX copies of the same drive read Halo0002 first); one move down; the slot: Halo0002 |
| G3 | repository, two copies | each S1's | G2 with the executable named (`HALO2_PORT_XBE`) | the same choices; joined at 123.8; both in map J from 166.2 to the end at 251; 2536 and 2534 ticks (30 a second); no fault line |

### What is left

- A seed for later runs must choose a main menu item before it ends
  (S1 does): without it the next run copies the cache again (G1).
- The order of a drive's profiles in the list is the host's order of
  the save folders (not the same under POSIX and Wine). The step does
  not depend on it, but a plan of fixed presses would.
- A profile that remembers an account signs in at once and then meets
  the service that does not answer. Going further needs a sign-in that
  ends connected, which takes an online service (scratch answers only,
  SC1 and SC2).
- A real Windows machine for the "datagram not delivered" path (Wine's
  sockets do not give it).

## Named profiles into a game on Windows copies, and a profile that remembers an account into a game (round 266)

Round 266 took round 265's profile steps up to a system link game in
the two cases round 265 had not: copies that are Windows programs (all
of them, or one of two), and a saved profile that remembers an account
while the console's automatic sign-in is on, which round 265 left at the
network problems dialog.

### The automatic sign-in is tried once a run

Read from the matched source:

- **Once a run.** `function_24ab0c`, which A on a saved profile calls
  while the transport has started (`function_24a30e`), sets `g_51ec90`
  whenever the automatic sign-in is on (`function_24aae8`), whether or
  not it finds the account. Nothing clears it, and `function_24aae8`
  answers no while it is set. So only the first profile taken in a run
  is signed in automatically. A watch of `g_51ec90` read 0, then 1 at
  the first A, in every run below that watched it (RC2, RG1, WRG1 and
  MRG1), on both copies (the client's profile remembers no account, and
  the flag is set all the same).
- **Cancel on the dialog** that ends that sign-in gives the title (the
  press-start screen alone, RC1 and RC2). START, and the list of
  profiles again; A on the same profile now opens the list of accounts.
- **The list of accounts** (`c_gamertag_select_list::v1`): "Don't sign
  in" first (its kind 0x1023: `handle_item` signs the profile in with
  no account), then the machine's accounts, then the item for a new
  account (0x1971: a choice dialog, then the dashboard's sign-up). Its
  focus goes to the account the profile remembers when that account is
  on the machine (`focus_signed_in_gamertag`). So for such a profile A
  there signs in with the account again: in RC1 the plan's A, made for
  "Don't sign in", started a second sign-in, which ended in the same
  dialog at 62.9 s.
- **Taking a profile clears the slot's account**
  (`s_player_slot_profile::initialize`), so "Don't sign in" after the
  retake is a sign-in with no account, and the main menu follows.
- **That sign-in makes the profile forget its account.** A sign-in with
  no account calls `function_190001` with an empty name, which writes it
  over the remembered account (+0x48 of the profile's settings) and
  saves the profile. RC3 kept its drive: the profile file was rewritten
  2.6 s after the A on "Don't sign in", with zeros where PortPlayer was.
  So on this host a profile that remembers an account goes into a game
  only by being signed in with no account, and it remembers none
  afterwards: from RC3's drive, with the automatic sign-in on and the
  account on the machine, A on Halo0001 opened the list of accounts at
  once, with no sign-in call (RC4).

### What the runner does now

- **The profile step.** When the online task screen and a dialog follow
  A (the automatic sign-in, as round 265 read it) and the plan goes on
  to the list of accounts (every plan but `title-profile`), the step
  presses A on the dialog (Cancel, where its focus starts, round 248),
  START on the title, and takes the same profile again, by its name or
  in focus. The summary's profile line says so.
- **The `accounts` step** (new) answers the list of accounts in place of
  a fixed press: "Don't sign in" in every plan's way to the main menu,
  the first account in the sign-in plans. `AccountList` reads the list
  from the copy's memory like the list of profiles: the list is the
  screen's first member after `c_screen_with_menu` (+0x614), its pool's
  data are 0x74 bytes each, with the kind at +2 and the account's record
  at +4 (the gamertag at +0xc of it). These offsets were measured with
  `offsetof` through `port/probe.py`'s clang command, as round 265's
  were. The step moves the focus a checked tap at a time and presses A
  with the focus on the item wanted. When the list cannot be read it
  presses as the plans did before (A, or one move down and A). The
  summary lists the list as read.
- **The profile files.** The summary reads each copy's saved profiles
  from the game's own profile files (the name at +0x8, the remembered
  account at +0x48) at the start and at the end, and names what changed
  (`saved profiles (the game's profile files): at the start Halo0001
  (remembers PortPlayer), Halo0002; at the end Halo0001, Halo0002
  (Halo0001 forgot PortPlayer)`).

### The runs (round 266)

One link of the repository's files (`port/link.py --tag l14r266
--compiler clang --online-native --windows`, 126 s, 0 names missing in
the run image and both Windows images) and one of a scratch tree outside
the repository's files with round 265's three answers (POSIX only, 0
platform names missing). Software graphics, the loopback network; times
are seconds from each run's start; the game runs name the player's
executable for the loader (`HALO2_PORT_XBE`). The machine's load was
60 to 90 (other lanes), and a frame took 0.12 to 0.17 s in the game runs
(0.05 s in round 265's).

| Run | Image | Copies | Drives at the start | Asked | What it showed |
| --- | --- | --- | --- | --- | --- |
| P1 | repository | one | new | plan `main-menu` | Halo0001 made |
| P2 | repository | one | P1's | `--profile new` | Halo0002 made |
| S1 | repository | one | P2's | `--profile-name Halo0001`, a system link lobby until the cache holds slots 0 to 3; drives kept | two moves; the four slots at 170.1 |
| SC1 | scratch | one | S1's | `--profile-name Halo0001`, the Xbox Live item and PortPlayer; drives kept | `task_succeeded` at 77.2; Halo0001's file rewritten with PortPlayer at 0x48 |
| WG1 | repository | two, Windows | S1's | `--profile-name host=Halo0002 --profile-name client=Halo0001`, a system link game | host one move, client none (Wine's order: Halo0001 first); joined at 127.9; the lobby's picture lists Halo0002 and Halo0001; both in map J from 171.6 to the end at 300 (the game's tick count at 2189 and 2076); no fault line |
| MG1 | repository | POSIX host, Windows client | S1's | `--profile-name host=Halo0001 --profile-name client=Halo0002`, a system link game | the same drive listed Halo0002 first in the POSIX copy and Halo0001 first in the Windows copy; host none, client one move; joined at 127.0; the client's lobby: "Halo0001 is the party leader"; both in map J from 170 to the end at 300; no fault line |
| RC1 | repository | one | SC1's | automatic sign-in on, PortPlayer; `--profile-name Halo0001`, plan `main-menu` (the step's retake, before the `accounts` step) | the sign-in at once and its dialog (21.3); Cancel: the title (31.4); the profile again: the list of accounts (50.7); the plan's A there signed in with PortPlayer: the dialog again (62.9) |
| RC2 | repository | one | SC1's | RC1 with the `accounts` step | the list of accounts read "1 Don't sign in; 2 PortPlayer [focus]; 3 the new account item"; one tap up, A; the main menu at 63.9 |
| RC3 | repository | one | SC1's | RC2, drives kept | as RC2; Halo0001's file rewritten at 65.7 with no account |
| RC4 | repository | one | RC3's | automatic sign-in on, PortPlayer; `--profile-name Halo0001`, plan `title-profile` | the list read Halo0001 with no account; A: the list of accounts (20.2), no sign-in call |
| RG1 | repository | two | SC1's | automatic sign-in on, PortPlayer; `--profile-name host=Halo0001 --profile-name client=Halo0002`, a system link game | host: RC2's way to the main menu; client: the list of accounts with "Don't sign in" in focus; joined at 159.5; the host's lobby lists Halo0001 and Halo0002; both in map J from 203.3 to the end at 320; no fault line |
| WRG1 | repository | two, Windows | SC1's | RG1's settings | the same steps under Wine; joined at 158.0; both in map J from 201.9 to the end at 340; no fault line |
| SI2 | repository | one | SC1's | plan `xbox-live-sign-in`, PortPlayer, `--profile-name Halo0001` | at the title the list of accounts started on PortPlayer: up to "Don't sign in"; at the Xbox Live item (the profile had forgotten its account) on "Don't sign in": down to PortPlayer, A; the sign-in call from the list's `handle_item`, then the network problems dialog (73.0) |
| MRG1 | repository | Windows host, POSIX client | SC1's | RG1's settings | the Windows host: RC2's way (the list of accounts read under Wine); joined at 160.4; both in map J from 204.2 to the end at 330; no fault line; the summary's profile files: the host's drive "Halo0001 forgot PortPlayer", the client's (Halo0002 taken) the same |

Notes on the runs:

- **The checks from the game's side.** The lobby pictures (WG1's host,
  MG1's client, RG1's host) list both copies' profiles by name. In RC1
  and RC2 a watch of gamepad 0's slot profile (`g_54e8e0+0x218`, the
  name) read Halo0001 from the first A. The slot's word at +0x20c is
  0x100 less than the file index the list holds for the same profile,
  in every run of rounds 265 and 266 that watched it, so the name is the
  check to use.
- **The order.** In MG1 one drive's two copies listed the same two
  profiles in opposite orders (POSIX: Halo0002 first; Wine: Halo0001
  first), and each copy took its own by name.

### What is left

- A sign-in that ends connected, to take a profile that remembers an
  account into a game signed in, and to keep its account: it takes an
  online service (scratch answers only, SC1).
- One order of a drive's profiles on every host: lane 12's save search
  sorted by folder name, when it is on main (the step does not depend on
  it).
- A real Windows machine for the "datagram not delivered" path (Wine's
  sockets do not give it).

## A system link game from the menus to its end, and one order of a drive's profiles (round 267)

Round 267 took the two items round 266 left that this host can do. One
drive now lists its profiles in the same order on POSIX and Windows
copies (lane 12's save search by folder name is on main). And a system
link game goes from the menus to its end the way a player ends it: the
pause screen's end game item, the results on every copy, and the host's
way back to the lobby. That was run on POSIX copies, Windows copies and
both kinds together, with two and with four copies, with a second game
from the lobby the first one came back to, and with joining copies that
leave at the results. The other ways out of a running game were run
too: a joining copy that quits from its pause list, and a host that
does, after which the copies that stay have a new leader.

### One order of a drive's profiles

The runtime's save search hands the saves out by their folders' names
since lane 12's round 296 (`port/runtime/README.md`, "Saved games"). A
drive with four saved profiles, made one run at a time (P1 to P4), holds
the folders `00000001` to `00000004`; the host's own order of that
directory was 2, 3, 1, 4. A POSIX copy (O1) and a Windows copy (WO1) of
that drive read the same list: "create new profile", Halo0001, Halo0002,
Halo0003, with file indexes that rise in that order, then Halo0004 and
the game's own "Default" (O2 and WO2 below). In rounds 265 and 266 the
POSIX copies listed Halo0002 first and the Windows copies Halo0001.
Every game run of this round started each copy, POSIX or Windows, from a
copy of one drive, and every list read the same.

### A list of profiles that scrolls

The title's list has four item widgets. With four saved profiles the
list's pool holds six data ("create new profile", the four, and
"Default"), and the list scrolls: a move down from the fourth item puts
the next profile in the fourth item, with the focus still there. The
profile step waited for the focus to change its place, so in O1 it took
such a move for one the game had not made and tapped again (the list
scrolled once more, then went back to its top). The step now waits
until the item in focus stands for another profile or the focus has
another place. O2 (POSIX) took Halo0004 by name after four moves and WO2
(Windows) took "Default" after five; gamepad 0's slot profile then held
that name in each.

### What the game does at a game's end

Read from the matched source, then measured:

- **START in a multiplayer game** opens the multiplayer pause screen
  for that player (`window_manager_handle_multiplayer_event`, button 12,
  for a user with a player, while no other screen is in the way).
- **The pause list** (`c_mp_pause_game_list`'s constructor) holds, by
  the game's own item numbers: 0 quit, 1 the player's settings, 2 the
  handicap, 3 change teams (when the game allows it), 4 the squad's
  privacy and 5 end game. The last two are for the session's leader
  (`function_592f0`), and end game only while the game may end. The
  host's list in a system link game read "quit [focus]; settings;
  handicap; squad privacy; end game" in every run. A joining copy's read
  "quit [focus]; settings; handicap" (G5's client and W4's three).
- **End game asks first** (`mp_pause_game_list_choose_end_game`): choice
  dialog 0xaf. Its definition puts the focus on the second choice
  (`c_dialog_choice_screen::v19`: the definition's byte for it read 2
  in every run), and B is the second choice too. The first choice calls
  `function_19a1bd`, which asks the session for the game's end.
- **The end.** The game's own finish follows, then on every copy the
  session's post-game state (owner state 4), the main menu's map again,
  and the post-game statistics screen (`c_postgame_statistics_screen`).
  `function_232d77` fills the rows the screen shows from the game's
  results: the number of players, the game's type and a row for each
  player. From the first choice to the results took 7 to 16 s in the
  runs where the first host ended the game, and 16 to 24 s in Q5 to Q7
  (frames of 0.05 to 0.33 s).
- **B on the results** (`handle_back`): for the session's leader it is
  the way back to the lobby (`function_19a942`: owner state 1 on every
  copy, the same members). Any other machine is asked whether to leave
  (choice dialog 0x98, whose first choice is `function_233786`:
  `function_199e2e`). In run L4 two joining copies took that first
  choice: each had owner state 0 and the system link browser a second
  or two later, with the game it had left in the browser's list again,
  and the host's lobby listed the two members that stayed.
- **The lobby's white button** opens the last game's results again
  (`c_session_lobby_screen::v10`, button 5: `function_2510aa`, while the
  results have players) as screen 0xb9, where B only closes the screen
  (the screen's flag at +0x5ef0).
- **A game nobody ends** ends by its own rules. The lobby's default game
  on map J has a time limit of 8 minutes: run T1 below.
- **The pause list's first item, quit** (`mp_pause_game_list_choose_quit`)
  asks with one of fourteen choice dialogs, picked by the kind of game
  and by who asks. The first choice of each is
  `mp_pause_game_quit_confirmed`, which for a machine's only player
  leaves the sessions and goes back to the main menu (`function_199e3c`:
  `function_199e2e`, then the task screen of leaving). In a system link
  game a joining copy got dialog 0x37 ("leave game?") and the host
  dialog 0xa1 (the same question, and a line that names the end game
  item as the way to end the game for everyone). Both start with the
  focus on the second choice.
- **A joining copy that quits** (Q1) has owner state 0 and the main menu
  a second later. The game goes on for the others, and the results at
  its end keep the row of the player that left, in the last place.
- **A host that quits** (Q2 to Q7) has the main menu the same way. Each
  copy that stays shows the "please wait" screen of joining a session
  for one to three seconds, and one of them leads the session from then
  on. With one copy left its game ends by itself: "game over" in the
  map, and the results 11 to 12 s after the host's choice (Q2, Q4). With two
  or three left the game goes on (Q3: to the run's end, 13 minutes
  later). The pause list of the copy that leads now has the squad's
  privacy and end game items, and the others' have not; which copy
  that is differed from run to run (client3 of three in Q5, client of
  two in Q6, client2 of two in Q7). Its B on the results brings the
  lobby back for all of them, with the new leader named there; the
  host that left keeps its row in the results, in the last place.

### What the runner does now

`menu_run.py` has two more plans, `system-link-host-game-end` and
`system-link-join-game-end`, and the steps they are made of:

- **`in-game`**: the copy has been in the game for `--game-seconds` (45
  or 60 in these runs): its session's owner state is 3 and it shows no
  screen. When the results come up first, the game has ended by itself,
  and a host's end-game step is left out.
- **`end-game`** (the host): a tap of START; the pause list read from
  the copy's memory and the focus moved onto the end game item a checked
  tap at a time; A; the dialog read the same way, which must be dialog
  0xaf; the focus moved onto its first choice; A. The step ends when the
  dialog is gone. Nothing is pressed in a game on a list that was not
  read: the pause list's first item quits the game.
- **`results`** (the host): the results screen shown for 20 s, then a
  tap of B; the step ends with the lobby shown and the owner state 1.
- **`wait`** (a joining copy, which presses nothing after its join):
  until the copy shows the results with owner state 4, then the lobby
  with owner state 1.
- **`pause-look`** (`--pause-look`, a joining copy, 15 s into each
  game): START, the pause list read and noted, then B, which closes the
  pause screen with nothing chosen.
- **`review`** (`--review`, every copy, after the last game): the white
  button in the lobby, the results screen read to be the review (its
  flag), 10 s, then B, and the lobby alone again. B is tapped only on a
  screen read as the review.
- **`leave-results`** (`--leave COPY`, a joining copy): B on the first
  game's results, the dialog read, which must be dialog 0x98, the focus
  moved onto its first choice, A. The copy's plan ends there, and the
  host's waits no longer count it.
- **`quit-game`** (`--quit COPY`, any copy, 20 s into the first game):
  the end-game step's way with the pause list's first item and the
  dialog it asks with, which must be one of the fourteen; A on the
  first choice. The step ends when the copy's session is no longer in
  the game. A joining copy's plan ends there, and the host's waits no
  longer count it.
- **`end-if-leader`** and **`results-any`** (the copies that stay when
  the host quits): 25 s after the host's quit, and 8 s after one
  another, each staying copy opens its pause list. With an end game item
  there it leads the session and ends the game as a host does; with
  none it closes the list with B. When the game has ended by itself
  meanwhile, the step does nothing. On the results each of them taps B,
  again 8 s after one another: the lobby follows for the leader; any
  other copy gets the dialog that asks whether to leave (0x98), which
  the step reads and answers with B, its second choice, and then waits
  for the leader.
- The host's wait for its clients takes every joining copy (`after`
  with `*`), so one host plan serves one to three clients. `--games N`
  makes the game block N times, each next game started from the lobby
  the last one came back to.

What the runner reads for them, with the offsets of the matched classes
as the port's clang lays them out (`offsetof` through `port/probe.py`'s
clang command on scratch files, as in rounds 265 and 266):

| What | Where |
| --- | --- |
| the pause screen's list (`c_mp_pause_game_list`) | the screen + 0x614 |
| its five item widgets | the list + 0x88, 0x80 bytes each; an item's datum at +0x70 |
| a datum of its pool (`s_list_item_datum`) | 4 bytes, the game's item number at +2 |
| the choice dialog's number and its default choice | the screen + 0x610 (four bytes) and + 0xe14 (one byte) |
| the dialog's list and its two items | the screen + 0xe1c; the items at + 0x88 of it; an item's datum is its choice, 0 or 1 |
| the results screen's review flag | the screen + 0x5ef0 |
| the session's owner state | `g_527330` + 4 (0 none, 1 the lobby, 3 in the game, 4 post-game, 5 joining) |
| the results' rows | `g_51ec08` (players), `g_50224c` (the game's type), `g_55caf0` (0x114 bytes a row: the name at +0, the score's text at +0x40, the standing at +0x70, the place's text at +0xe0) |

The summary has, for each copy, the owner state at each change, a line
for each game (in the game from, post-game from, the lobby again from),
the pause list and the dialogs as read each time a step acted, and the
results' rows each time the results screen came up. Each copy also gets
`session.txt` and `results.txt` in its folder.

### The runs (round 267)

One link of the repository's files (`port/link.py --tag l14r267
--compiler clang --online-native --windows`, 213 s, 0 names missing in
the run image and both Windows images). Software graphics, the loopback
network; times are seconds from each run's start; the game runs name the
player's executable for the loader (`HALO2_PORT_XBE`). The machine's load
was 60 to 130 (other lanes) for the runs down to T1, 10 to 60 for L4 and
V1, and 35 to 90 for the Q runs and R1; a frame took 0.05 to 0.19 s, and
0.13 to 0.33 s in the Q runs. Each copy of a game run started from its
own copy of S1's drive and took its profile by name.

| Run | Copies | Asked | What it showed |
| --- | --- | --- | --- |
| P1 to P4 | one | plan `main-menu` on a new drive, then three times `--profile new` on the drive before | Halo0001 to Halo0004 made, each about 41 s into its run |
| S1 | one | P4's drive, `--profile-name Halo0001`, a system link lobby until the cache holds slots 0 to 3; drives kept | the four slots at 257.3 |
| O1 | one | P4's drive, `--profile-name Nobody`, plan `title-profile` | the list: create new profile [focus], Halo0001, Halo0002, Halo0003; six in the list's pool; the step (before this round's change) lost its place at the scroll |
| WO1 | one, Windows | the same | the same list in the same order |
| O2 | one | P4's drive, `--profile-name Halo0004` | the fourth move scrolled the list to Halo0001 to Halo0004; A; the slot: Halo0004 |
| WO2 | one, Windows | P4's drive, `--profile-name Default` | two scrolls, to Halo0002, Halo0003, Halo0004, Default; A; the slot: Default |
| G1 | two | the game-end plans, 45 s in the map | joined at 129.7; in the game from 174.9; START 223.5; the end asked at 238.9; the results on both from 254.4 (two players); the host's B 274.8; the lobby again on both at 275.8 |
| WG1 | two, Windows | the same | joined 131.4; in the game from 175.6; the end asked 238.9; the results 251.4 (the same two rows on both copies); the lobby again 273.8 |
| MG1 | POSIX host, Windows client | the same, `--games 2` | joined 133.1; game 1: in the game 177.4, the end asked 240.5, the results 252.9, the lobby 275.3; game 2, started from that lobby: 297.9, 362.0, 375.4, 397.7 |
| G4 | four | the same, one game | the three clients joined at 129.8; in the game from 173.6; the end asked 236.2; the results on all four from 250.8, the same four rows on each; the lobby again on all four at 273.6 |
| M4 | Windows host, POSIX client, Windows client2, POSIX client3 | `--games 2 --review` | joined 132.4; game 1: 176.1, 240.2, 255.7, 277.3; game 2: 301.7, 365.0, 377.4, 400.2; the same four rows on every copy both times; the white button 409.7, the results again as the review 410.7, B 421.0, the lobby alone 423.3, on all four |
| G5 | two | `--pause-look --review`, 60 s in the map | the client's pause list at 197.2: quit [focus], settings, handicap; B closed it; the end asked 253.8; the results 265.0; the lobby 286.4; the review closed 309.1 on both |
| W4 | four, Windows | `--pause-look --review`, 60 s in the map | joined 131.0 to 132.1; each client's pause list at 198.9: quit [focus], settings, handicap; the end asked 254.3; the results on all four from 269.8, four rows; the lobby 292.3; the review closed 315.0 on all four |
| T1 | two | `--game-seconds 3000`: nobody ends the game | in the game from 174.3; the game ended by itself at 1118.1, with its tick count at 14,606 a second before (8 minutes of 30 ticks, and the finish); the results on both copies (their picture: an average life of 7:59 and 8:00); the host's B 1138.2; the lobby again 1139.2 |
| L4 | POSIX host, Windows client and POSIX client2 that leave, Windows client3 that stays | `--games 2 --leave client --leave client2`, 45 s in the map | joined 125.2; game 1: in the game 169.4, the end asked 232.9, the results on all four from 240.9, four rows; each leaving copy: B 246.1, dialog 0x98 with the focus on its second choice, up, A 251.2, owner state 0 at 252.2 and the system link browser alone at 253.4; the host's B 261.5, the lobby 262.5 with the host and client3; game 2 with those two: 285.2, 348.8, the results 357.1 with two rows, the lobby 378.5 |
| V1 | Windows host, POSIX client | `--games 2`, 45 s in the map, on the runner as it reads the dialog's byte | joined 123.9; game 1: 168.4, 230.9, 244.4, 265.7; game 2: 289.2, 352.6, 364.9, 386.2; the dialog's default choice read 2 in both games |
| Q1 | POSIX host, Windows client that quits, POSIX client2 | `--quit client`, 45 s in the map | in the game 173.3; the client's pause list at 201.5: quit [focus], settings, handicap; A; dialog 0x37, the focus on its second choice; up, A 206.7; owner state 0 and the main menu at 207.7; the host's end asked 236.6; the results on the host and client2 from 245.0 with three rows, the one that left third; the lobby again 266.7 with those two |
| Q2 | two; the host quits | `--quit host`, before the staying copies' steps were written | the host's pause list at 200.6, A on quit; dialog 0xa1; up, A 205.8; the main menu 207.0. The client: the joining screen at 207.0 for a second, "game over" in the map, post-game from 218.2, the results with two rows (the host second) and "done" at its B |
| Q3 | Windows host that quits, POSIX client, Windows client2, POSIX client3 | the same | the host's quit 205.0, its main menu 207.1; the three others: the joining screen 206.0 for one to three seconds, then in the game with owner state 3 to the run's end at 1000 s (a tick count of 14,434 on client at 999 s) |
| Q4 | POSIX host that quits, Windows client | `--quit host` | the host's quit 209.7, its main menu 211.8; the client: post-game 221.0, the results with two rows; its B 242.7; the lobby 243.7 with owner state 1 |
| Q5 | Windows host that quits, POSIX client, Windows client2, POSIX client3 | `--quit host` | the host's quit 212.2, its main menu 214.2; the pause lists of client (244.8) and client2 (253.2) have no end game item; client3's (264.7) has: the end asked 272.5; the results on all three from 297.1, four rows, the host fourth; B on client 318.1 and client2 325.4: dialog 0x98, answered with B; client3's B 333.9; the lobby on all three 334.9 (client2's picture: three players, Halo0004 the leader, which is client3's profile) |
| Q6 | three, Windows; the host quits | `--quit host` | the host's quit 211.6, its main menu 213.7; client's pause list has the end game item: the end asked 254.0; client2's (252.0) has none; the results on both from 269.5, three rows, the host third; client's B 290.5; the lobby on both 291.5 |
| Q7 | three; the host quits | `--quit host` | the host's quit 214.5, its main menu 217.6; client's pause list (248.5) has no end game item; client2's has: the end asked 268.4; the results on both from 292.2; client's B 312.3: dialog 0x98, answered with B; client2's B 320.8; the lobby on both 321.8 |
| R1 | POSIX host, Windows client | `--games 2 --review --pause-look`, 45 s in the map, on the runner as it is at the round's end | joined 126.0; game 1: 169.5, 230.9, 238.1, 259.3; game 2: 281.7, 344.4, 352.5, 373.8; the client's pause list at 191.0 and 303.2: quit [focus], settings, handicap; the review opened 383.9 and closed 395.1 and 396.1 |

Notes on the runs:

- **Every plan ran to its last step** in the game runs but Q3's three
  staying copies, whose plans of that time waited for results that did
  not come (the game went on); Q5 is the same run with the steps that
  follow from it. No copy wrote a fault line. The POSIX copies end at
  the runner's signal and the Windows copies end themselves when asked,
  as before; at Q3's time limit its Windows copies ended by their own
  limit.
- **The results' rows are the same on every copy of a run**, read from
  each copy's memory: the same players in the same order, score 0 and
  first place for all (nobody fires in these runs). The pictures agree:
  the host's results screen has "done" at its B and a joining copy's has
  "leave".
- **The checks from the game's side**: the owner state (1, 3, 4, 1) and
  the scenario's type (`g_4e0350->0x10`: 2 at the menus, 1 in the map, 2
  again from the results on) changed on every copy of a run within the
  runner's read of once a second (0 to 1.1 s apart); the game's tick
  count began again from 0 in each game.
- **The lobby after a game** lists the same members (G1's picture: two
  players; MG1's Windows client after game 2 names the host's profile
  as the leader), and its first item starts the next game (MG1, M4, L4,
  V1, R1). After L4's two copies left, the host's lobby named two players,
  the host and client3, and the second game's results had their two
  rows on both.
- **A copy that leaves** (L4) keeps running: its picture at the run's
  end is the system link browser with its own "create new game" item
  and the host's game under it.
- **The dialog's default choice is one byte.** The runner read four at
  first, and in the second game of a session the three bytes after it
  were not zero (the read said 65538 in MG1, M4 and L4, with the focus
  on the second choice as before). It reads the byte now (V1: 2 in both
  games).

### What is left

- A sign-in that ends connected, to take a profile that remembers an
  account into a game signed in and keep its account: it takes an
  online service (scratch answers only, round 266's SC1).
- A real Windows machine for the "datagram not delivered" path (Wine's
  sockets do not give it).
- Nothing else of the menus' way through a system link game is open on
  this host: profiles by name, the join, the game, its end by the host
  or by its time limit, the results, a joining copy's leave there, a
  joining copy's and a host's quit from a running game with the new
  leader's way on, the lobby again and a second game run on POSIX,
  Windows and mixed copies. The two things not tried then, a game ended
  by its score and a second game started by a leader that was not the
  first host, are the next section's.

## A game that ends by its score, and a new leader's second game (round 268)

Round 268 took the two things round 267 had not tried. The players of a
system link game fight in the map until one of them has the game's score
to win, and the results and the lobby follow by themselves and by the
host's button as before. And when the host quits a running game, the
copy that leads the session from then on starts the next game from the
lobby and ends it, and the others follow it. Both were run on POSIX
copies, on Windows copies and on both kinds together.

### What the game does

Read from the matched source, then from the copies' memory:

- **The limits.** The lobby's default game on map J is won by a score of
  25 and has a time limit of 8 minutes (`g_4e6948`, the game's options:
  25 and 480 seconds). The clock is the game's own tick count, so on a
  loaded machine the 8 minutes are 14,400 ticks however long they take.
- **The end by score.** The kill that brings a player to the score to win
  makes the game's engine finish the round (`function_15b3a0`): the
  round's state leaves "played", no point counts any more, and the same
  finish follows as after a time limit or a leader's end of the game:
  post-game on every copy, the main menu's map, the results screen.
- **A new leader.** `function_592f0` says whether a machine leads its
  session: the session is live and the machine's own member number is the
  leader's. When the host leaves a running game one of the staying copies
  answers yes within about a second, before any pause list is opened. In
  the lobby the first item starts the next game for that copy exactly as
  it does for a first host.

### How a copy's player fights

`menu_fight.py` steers each copy's player from outside. It reads the
copy's memory and writes lines of the pad file; it writes nothing to the
copy's memory, so what the game does with the sticks and buttons is all
its own code.

- **The map as a grid.** Once a map is loaded, the structure's collision
  mesh and its placed instances are read as the game's own code reads
  them, and laid out in columns 0.2 wide: the heights a player can stand
  at, and what is solid at each height in layers of 0.1. On map J that is
  8,195 surfaces and 464,957 places. The surfaces are shared out to four
  processes and laid out once for all the copies of a run, which hold the
  same map (12 to 41 s on a loaded machine; one process for each copy
  took 185 s). Nothing of it is written to a file.
- **The way.** The cheapest way over the grid to the nearest living
  enemy: steps, drops of up to 4, jumps onto a floor up to 0.6 higher.
  It is made again as the enemy moves. A player that does not move for a
  while jumps or steps aside, and the place that stopped it costs more
  from then on.
- **The fight.** With a clear line to an enemy within 7, the view is
  turned onto the enemy's middle and the trigger held while the aim is
  within its width; at 1.0 or nearer, a melee blow. Up to 14 away a
  player that sees an enemy fires on its way to it. With few rounds left
  the player walks over the place its last enemy fell at, where the game
  hands it the rounds of the same weapon.
- **One of two waits.** Two players that each walk to where the other is
  can change places for ever: in a first run the three players walked
  for over 100 s on two floors, two of them in sight of each other,
  without a shot. So the player that fires (or the first of two that do)
  stands still for 600 ticks when it has walked for 300 without a fight,
  and at once when it sees the other, and the other comes to it.
- **Who fires.** With `--fight` alone every player does, and the kills are
  shared out among them. With `--fight-copy COPY` only that copy's player
  fires and strikes, and the others walk to it, so one player gets all
  the points: three players that all fire made a kill about every 280
  ticks, which is some 17 points each in the 14,400 ticks of the time
  limit, short of the 25 to win.
- **The view.** The right stick's effect is far from straight. Measured
  on two copies, in radians a game tick across: 0.003 at 0.30, 0.02 at
  0.45, 0.036 at 0.60, 0.10 at 0.75, 0.43 at 0.90, 0.6 at a full stick;
  up and down it is about a third of that. The player picks the
  deflection for the turn it wants from a table for each axis.
- **The end.** The game's own state says when the round is over, and
  from then on nothing is pressed.

The pad file's new line, `steer READS [BUTTON ...] [left X Y] [right X Y]`
(`menu_pad.c`), sets the whole gamepad at the game's next read and holds
it for READS reads. A later line takes its place at once, so a slow
runner leaves a player standing after three reads instead of walking on.

What is read, with the offsets of the matched classes as the port's
clang lays them out:

| What | Where |
| --- | --- |
| whether the copy leads its session | `g_527330` + 0x34, the session: its state + 0x741c, its own member + 0x72d8, the leader + 0x50 |
| the score to win and the time limit | `g_4e6948` + 0x18c and + 0x190 (seconds) |
| each player's score | `g_4e9ae8` + 0x308, 0x1c bytes each |
| the round's state, and the finish | `g_4e9ae8` + 0x6c (1: played) and + 0xc04 (2: finishing) |
| the players and their units | `g_4e8c24`'s pool, 0x21c bytes each, the unit at + 0x2c |
| a unit's centre, place and vitality | the object + 0x30, + 0x64 and + 0xe4 |
| the view's angles | `g_4ed284` + 0x14 + 0x10 |
| the collision mesh | `g_4e0340`; the placed instances from `g_4e0348` + 0x140, their sections from + 0x13c |

### What the runner does for the new leader

With `--quit host --games N` the copies that stay go on after the first
game's results:

- **`start-if-leader`**: in the lobby the game came back to, 15 s after
  it is shown, each staying copy asks its own memory whether it leads the
  session. The one that does taps A on the lobby's first item, which
  starts the next game; any other waits. The step ends on each copy with
  its session in the game.
- Then the steps the round before had: `in-game`, `end-if-leader`, the
  results and `results-any`, for each further game.

The same read goes to `session.txt` and to the summary ("leads the
session" and "does not lead the session", with the time). It agreed with
the pause lists in every run: only the copy whose memory said it leads
had the end game item in its list.

### The runs (round 268)

One link of the repository's files (`port/link.py --compiler clang
--online-native --windows`, 0 names missing in the run image and both
Windows images). Software graphics, the loopback network; times are
seconds from each run's start; the game runs name the player's executable
for the loader (`HALO2_PORT_XBE`). Each copy started from its own copy of
one drive with four saved profiles and took its profile by name (the
host Halo0001, client Halo0002, client2 Halo0003). The machine's load was
150 to 280 (mostly other lanes), and a frame took 0.28 to 0.90 s.

The new leader's second game (`--quit host --games 2`, 45 s in the map;
N1 to N3 with three copies, N4 with two):

| Run | Copies | The host's quit | The new leader | Game 1 | Game 2 |
| --- | --- | --- | --- | --- | --- |
| N1 | POSIX | 222.4 | client2, from 222.4 by its memory; client's pause list has no end game item | the end asked 275.6; the results on both 315.0, three rows, the host third; the lobby 345.3 | client2's A 361.9; in the game 378.4; the end asked 450.1; the results on both 485.2, two rows; the lobby 516.2 |
| N2 | Windows | 220.2 | client, from 221.2 | 264.2; 295.3, three rows; 317.9 | client's A 333.3; 348.9; 415.0; 442.0, two rows; 465.0 |
| N3 | POSIX host, Windows client, POSIX client2 | 461.9 (its map cache was filled in the run) | the Windows client, from 461.9 | 506.1; 536.5, three rows; 559.1 | client's A 575.5; 590.8; 656.5; 684.1, two rows; 707.1 |
| N4 | POSIX host, Windows client (one copy left) | 219.7 | client, from 220.7 | it ends by itself; 249.6, two rows, the host second; 273.4 | client's A 288.9; 302.3; 369.3; 408.4, one row; 430.8 |

The game ended by its score (`--fight --fight-copy COPY`, three copies on
map J, the lobby's default game; N5 is described below):

| Run | Copies | Who fires | The first point | The 25th point and the round over | The results | The lobby again |
| --- | --- | --- | --- | --- | --- | --- |
| F4 | POSIX | client2 | 269.3 | 1420.4, the host's tick count at 6,171 | 1458.3 on the host, 1459.3 on the others: Halo0003 25, first; Halo0002 0 and Halo0001 0 | 1481.0 on all three |
| F5 | POSIX host and client2, Windows client | the Windows client | 237.8 | 1303.1, 6,321 | 1350.3 on all three: Halo0002 25, first; Halo0001 0, Halo0003 0 | 1374.0 on all three |
| F6 | Windows | the host | 284.2 | 2234.1, 8,608 | 2291.3 on the host and client, 2292.3 on client2: Halo0001 25, first; Halo0002 0, Halo0003 0 | 2314.9 on all three |
| N5 | POSIX client, the new leader, and Windows client2, in the second game after the POSIX host quit the first | client2 | 413.3 | 3118.3, 11,257 on the leader; 3123.3 on client2 | 3214.0 on both: Halo0003 25, first; Halo0002 0 | 3236.6 on both |

Notes on the runs:

- **Nobody ended these games.** No copy opened a pause screen and no plan
  step pressed anything between the lobby's start and the results. The
  round was over in the step in which a score reached 25, on every copy
  of the run within five seconds, with the leader's tick count at 43 to
  60 percent of the time limit's 14,400 (78 in N5).
- **The scores agree on every copy.** Each copy's own memory showed the
  same scores in the same order from 0 to 25, within about two seconds
  of one another (five at N5's last point, where client2's frames were
  slow). The tick counts are each copy's own and drift apart: at F4's
  end they were 6,171 on the host, 7,696 on client and 5,339 on client2.
  The leader's is the game's clock. The results' rows were the same on
  every copy, and the results screen's picture says the same: in F5
  Halo0002 first with a score of 25, a best spree of 25 and an average
  life of 3:30, which is the host's 6,321 ticks at 30 a second.
- **A kill took about 240 ticks** in F4 and F5 and 330 in F6, with one
  player firing: about 160 until the player that fell is back, then its
  way to the shooter. In F6 the players were held in place more often (45
  times in all, against 5 in each of the others), and one kill took
  1,180 ticks. With one player to walk to the shooter (N5) it was 450.
  The games took 19 to 46 minutes in the map at 4 to 6 ticks a second.
- **No copy wrote a fault line** in any run, and every plan ran to its
  last step.
- **Both at once** (N5, `--quit host --games 2 --fight --fight-copy
  client2`): the host quit the first game (217.2), client led the session
  from 218.2, ended that game (261.5) and started the second from the
  lobby (333.6), and that one ended by its score with the two players
  left.

### What is left

- A sign-in that ends connected, to take a profile that remembers an
  account into a game signed in and keep its account: it takes an
  online service (scratch answers only, round 266's SC1).
- A real Windows machine for the "datagram not delivered" path (Wine's
  sockets do not give it).
- Nothing else of a system link game is open on this host.

## A system link game, as far as it goes

`system_link_game_test.py` runs three copies of the whole game, each with
the game's maps on its `d:` drive, its own port base and its own drive
folders (deleted after the run). All three take the game's own way in:
the main menu is loaded first (`--way-in direct` leaves it out, as round
228 had to). The connections keep the game's own clients. Each copy paces
its frames by the port's 60 Hz blank count as the game's main loop does
(30 ticks a second; before round 231 the test slept 16 ms a frame and the
game ran twice as fast).

In the map, each copy runs `--map-seconds` of frames (10 by default) and
samples every player's unit position each frame. Every copy plugs a
gamepad in (`port/runtime`'s scripted gamepad slot 0) and walks its own
player, the first of its local players (`g_4e8c20`): the stick still for
a second, then forward, right, back and left for two seconds each on the
host; on a client right, forward, left and back, each pushed for a second
and let go for a second. A client's stick reaches the host only through
the game's own networking. Each copy checks that its
game time advances and that no player hangs in the air at the end (a
unit that stood still for the last second has the ground within 0.5
under it). The host checks that its own player walks on the ground (more
than 2 across on steps that rise or drop no more than they go across)
and that every other player walks there too (more than 1 across, on its
one unit), then writes its samples to the shared folder. A client reads
them and checks that it has the players where the host has them (within
0.25 of the host's path, a quarter second either side, at nine in ten
samples), that it sees the host's player walk on the ground (at least
three quarters of what the host has), that its own player walks on its
own ground, and that the host has that walk too. The game runs
distributed (the host's world in mode 5, a client's in mode 4,
`g_4e6948`), so a client takes the host's game state for each player's
unit, not the host's inputs; the synchronous block counters stay 0.

After the frames the host ends the game for everyone as the pause menu's
choice does (`function_19a1bd`, 0x19a1bd): the game's own finish
countdown (`game_finish`, 0x1388e0, 210 ticks), then on every copy the
session's post-game state (owner state 4, session type 5), the main
menu's map loaded again and the members kept. The host then takes the
session back to the lobby as the post-game screens do (`function_19a942`,
0x19a942; owner state 1, session type 1) and the copies play a second
game with the same members. Options: `--clients N` (1 to 3; the session
then has N + 1 machines and every client checks its own player),
`--variant N` (the default game variant's type: 0 slayer, 1 oddball, 2
juggernaut, 3 king of the hill, 4 capture the flag, 5 assault, 6
territories), `--actions 1` (after ten seconds every gamepad also
presses its buttons and triggers in a cycle: a jump, a burst of fire
with a short step forward and back, a grenade, a melee, a reload, the
other weapon, a crouch; the game must then make objects; the step is
there because of stop 9), `--actions 2` (every player walks one way without
end: a fall, a death and a respawn on most maps), `--actions 3` (the
varied actions, below), `--actions 4` (the vehicle fire, below), `--voice`
(every copy has a headset and talks, in the lobby and in the map;
below), `--speak FILE` (the sound headset, below; with `--speakers` the
last client has none and hears through the speakers; with `--host-sound`
the sound output and the headset play through the host's own sound
calls, round 255), `--lag D,J,L` (a worse
link between the copies, below), `--late` (the last client joins when the
game is on, below), `--vanish client|host` (a machine goes without a word,
below), `--no-client-stick` (the clients plug no gamepad in and their
players must stand, as before round 233), `--no-end` and `--one-game`.

`--actions 3` (round 235) runs a cycle of forty seconds of game time on
every gamepad, the same cycle on every copy because each reads the game's
own tick count. Fourteen seconds on foot: a strafe each way with the
trigger held, a slow turn, a crouched walk, a running jump, a walk back
with a fast turn, a look up and a grenade, a melee, the other weapon, the
zoom. Then nine seconds at a vehicle, if the map has one, in ten tries
of 0.9 s. At the start of a try the host puts each seatless player that
is alive beside a vehicle of its own, one player to a vehicle (with the
game's own calls that move a unit, `function_b9a50`, 0xb9a50, and
`function_b75a0`, 0xb75a0). Since round 248 (after lane 12's round 277,
below) the vehicles a try may use are those that no player rides, that
stand within 3 of their first place, and that are low: their first place
is no more than 2 above the lowest vehicle's. A player left over when
there are fewer such vehicles than seatless players waits for the next
try; the order turns with the tries. (Until round 257 that held only in
a try's first frame: the host deals with the seatless players in every
frame of a try, and a player left over was put in the next frame beside
a vehicle already given. Now a vehicle given in a try goes to nobody
else in that try.) Each place is the next of a table
of sides and distances (0.9, 1.3 or 1.8 from the vehicle's origin; which
place gets a seat depends on the kind of vehicle). Since round 257 a
place of the table that is in a kill volume, or within 2 of a player
who stays where it is or of a place given before it in the try, is
passed over for the next one; when all 24 are, the player is not put in
that try ("The seat tries' and the vehicle fire's places" above). Each copy whose own
player is alive and seatless turns it to face the nearest such vehicle
within 3 (`function_1874b0`, 0x1874b0) and then holds its X button for
0.6 s; with no such vehicle beside it, X stays up. Twelve seconds of
driving with turns and the triggers, a second of X to leave, four
seconds on foot again. A copy counts a player as seated while its unit
has a parent object (offset 0x14); the unit's position is then the
parent's place plus its own (`function_b9dd0`, 0xb9dd0). With a vehicle
on the map each copy checks that its own player took a seat with its
gamepad if it had a try that met every condition (alive and seatless
beside such a vehicle, X down); it prints how many tries met them, how
many it waited with no such vehicle beside it, and how many it was dead.
A try whose vehicle goes to another player before this copy's player
sits (a player the host put beside the same vehicle got in first), that
leaves its place, or whose player dies, is a lost try: printed apart
(with the player who took the vehicle) and not counted as a miss.
A client also checks that the host had its player in a seat when the
client had (and not when it had not). Run it with `--map-seconds 60` or
more.

**X only while alive (round 248).** In every action cycle a copy presses
X only while its own player has a unit. Lane 12's round 277 found why
this matters. In a game where every player is on one team, a player
killed by a teammate who presses X while dead asks the game to boot the
killer's machine. That is retail's betrayal boot (`function_14d3a0`, then
`game_engine_boot_player`, or a client's request through
`function_a9400`), and all of it is matched code. When the killer was the
host's own player, the host booted itself and the game lost its host.
The test used to hold X in every seat try on every seatless copy, dead or
not. Lane 12 also found that the seat check measured the schedule, not
the game: two of the five vehicles on lane 12's map L stand raised and their seats are
seldom reached from the places used, and in the second window the low
ones were ridden or driven off. Hence the conditions above.

Round 248's runs (four copies, `--actions 3 --clients 3 --map-seconds
70`, two games each, on the stops 5 and 6 scratch tree of round 242):
on map K (six vehicles, variant 4) every check passed; each copy had one
or two tries that met every condition and its player sat (614 to 645
samples), with 7 waits and no dead tries. On map M (four vehicles, two of
them low, variant 6) the first run failed two clients' seat checks: the
host put players 0 and 1 beside the two low vehicles, and the copies of
players 2 and 3 found the same vehicles free beside their players at
the first press, held X, and never sat, because players 0 and 1 got in
first. With the lost-try rule the same run passed every check (menu 3 of
3, host 45 of 45, clients 50 of 50 each): those copies print one lost
try a game, the vehicle taken by player 0 or 1, and no miss.

`--actions 4` (round 237) is the vehicle fire: weapons fired from a
vehicle at another player. (Maps are named here by letter, map A to map E;
this repo does not name the game's maps.) The players take turns, one a cycle of thirty
seconds of game time, in the order of their player slots (the same on
every copy, by the game's tick count). In the first nine seconds the
cycle's shooter is put beside a vehicle and holds its X button, as in
the seat tries above, but only at vehicles with a weapon and a gunner's
seat; a seat that is not a gunner's (a driver's or a passenger's) it
leaves again with X, and the next try puts it at the next place. A
seat's flags have the driver at bit 2 and the gunner at bit 3, and the
vehicle keeps its gunner's unit at 0x24c (`function_cc810`, 0xcc810);
the unit's seat is at 0x1fc and the tag's seats at 0x1c8 and 0x1cc
(`units.cpp`). Once the shooter sits, the host puts every other player 8
from that vehicle, 2 apart, facing it (a move long enough to hold on
every copy, below). The way out is the vehicle's forward, or else the
first eighth of a turn either side of it, then behind it, with ground
under the place and, to each of the others' places, a clear line for
the game's collision ray (0x1697c0, with the flags of the projectile's
path test, 0x2480000f) from 0.4 above the vehicle's origin (where its
shots begin, below) to 0.5 above the ground there (the point the
shooter aims at). Each way is tried with the others side by side
across it, then with the pair moved 2 to its left and then 2 to its
right. When no way out is clear at 8, the same ways are tried at 12 and
then at 16 (round 239), and the first clear one is taken; when none is
clear at any of the three, the others stand 8 in the vehicle's forward,
and the host prints what stops each forward line (the level, or an
object, with where). Since round 257 a way with a place in a kill volume,
or within 2 of a player who stays where it is, is passed over as one that
is not clear is. The forward of the last case is taken only if its
places keep those rules; if they do not, the first way with the ground
there whose places do is taken (its lines not clear), and when there is
none, nobody is put. The line that says which way was taken gives the
vehicle's nose pitch too: a weapon its driver fires points where the
vehicle points. On map E nobody was hurt before the line was
tested; with the test, the ray found the line ahead of the vehicle
blocked in 3 of 4 cycles. At 8 alone the platform turret on map E and
a vehicle there that its driver fires had no clear way out (round 238);
at 12 both have one, and both hurt from there (round 239, below). For six seconds the shooter's copy turns its
player to its target and holds the right trigger, then X takes it out
again. The target is the nearest other player at the fire's first
frame, held for the whole fire (round 238: picked anew each frame, the
aim swung between the two, who stand at about the same distance, and a
turret's gun, which turns only so far a tick, ended between them). Every copy keeps each cycle: the shooter's seat, the objects
made, the frames in which the vehicle's weapon had a barrel firing, and
each other player's shield and body (the object's vitality at
0xf0 and 0xec, `damage.cpp`) at the fire's start and at their lowest, or
that its unit was killed. With a vehicle on the map, the host checks
that some shooter sat in one and fired (a barrel of its weapon fired),
and that a shooter hurt another
player from its seat. The host hands its cycles to the clients
(`host-fire`), and a client checks that it saw every hurt the host saw:
the same player, in the same cycle. Run it with `--map-seconds 100` or
more (three turns). A seat that is only a driver's does not fire: in
round 237's first runs the shooters took the driver's seat of the
6-seat vehicles on map A, which have no gunner's seat, held the
trigger for six seconds and made no object at all. From the one gunner's
seat of the 5-seat ones there, the shooters fired and killed the other
player in every cycle. A vehicle whose gunner held the trigger through a
whole fire and hurt nobody is left out of that copy's later cycles (not
the last one with a weapon), with a line saying so. The client's check stands on the
game's own state: an object's replicated state carries its body and
shield vitality (`function_a69a0`, 0xa69a0, "body-vitality-exists" and
"shield-vitality-exists").

What round 238 found about the vehicles that hurt nobody (scratch prints
of the vehicle's weapon each frame of a fire, of every projectile's
path test, `function_fc030`, 0xfc030, with what the game's ray hit, and
of the seat facing clamp, 0x187510; not kept in the test):

- The 1-seat vehicles do fire. Their one seat is a gunner's and not a
  driver's (the vehicle has no driver at 0x248). The weapon's barrel
  (the weapon object keeps two from 0x1a4, 0x34 bytes each, the state in
  the second byte) is in its firing state, 1, for the whole fire, and
  fires every third tick (the barrel update, 0xfdfb0, fires it through
  0x102fb0, which sets the barrel's timer back to 0). Their projectiles
  end in the tick that makes them, so no frame ever sees one, and the
  object count stays flat even for the one on map E that killed both
  other players. Round 237's "made no object" was that, not silence;
  the test now counts the barrel's firing frames instead.
- The other 1-seat vehicle on map E stands on a raised platform. Its
  shots begin about 0.4 above its origin and hit the platform's edge 3
  from it (hit type 3), every one. Three things in the test hid that,
  and all three are changed. The line began 1.2 above the origin and
  passed over the edge; it begins at 0.4. The shooter aimed at whichever
  other player was nearer in each frame; the two stand 2 apart at about
  the same distance, so the aim swung 14 degrees between them, and the
  gun, which may lead its aim by no more than 5 degrees (the seat's
  range in 0x187510), moved between the two and hit neither; the
  target is now held for the fire, and the gun then holds within a
  degree of it. And the line went to the middle between the two places,
  0.8 above the ground, where the shooter aims 0.5 above a unit at
  either place; that line passed the edge while the shots at the
  farther place hit it. The test now tests the line to each place, at
  the height the shooter aims at, with the projectile's ray flags; it
  finds no clear way out from that vehicle, nor from the 5-seat one
  below, and both are left out after their cycle.
- On map D, both 1-seat vehicles turn their gunner's aim (the unit's
  desired aiming vector at 0x15c, the one its replicated state carries)
  nowhere near the target. For one it stays at a pitch of -85.5 degrees
  (the player control's lowest, 1.4922565 radians in `function_187510`,
  0x187510) while the test asks for -23; for the other it swings from
  76 degrees off the target's heading onto it and back every four
  seconds, 23 to 53 degrees down where the test asks for 16. Their shots
  mostly hit the ground within 0.4 of them. The cause is a game-source
  value the port never sets. 0x187510 bounds a seat's pitch by its
  camera's range (-50 to 50 degrees for these), moved by how far the
  vehicle leans: 90 degrees less the angle between the facing, laid
  flat, and the vehicle's up vector, from `function_11ce20` (0x11ce20,
  `unknown_11cc90.cpp`). That helper, and its 2D twin 0x11cd20, finds
  the angle from the half angle and, when the two vectors point apart,
  takes it from pi: `g_5476c4 - result`. `g_5476c4` (`globals.cpp`) has
  no value in the port, so it is 0, and every angle over 90 degrees
  comes out negative (-88.9 for 91.1). The first vehicle leans 10
  degrees and the test faces it away from its lean, so the angle came
  out 178.9 where -1.2 is right, both bounds went past -85.5 and were
  pinned there, and so was the pitch (a scratch print in 0x187510). With
  `g_5476c4` set to pi on a scratch copy, it aims where it is told
  (9.7/-22.0 asked, 9.7/-22.0 held; bounds -40.3 to 59.7), and the other
  holds the target's heading (-90.3/-16.0) and killed in its cycle. The
  first still hurt nobody: no line from it is clear, and its shots at
  -22 hit the ground 0.4 from it. The ones on map E stand level, so the
  angle stays at 90 and their bounds hold. `g_5476c8`
  (`unknown_11d180.cpp`), the 2 pi that 0x11d790 and the vehicle
  steering in 0xf4800 subtract a turn of more than a half from, has no
  value either. Other callers of 0x11ce20 that meet angles over 90
  degrees: a projectile's impact angle (`projectiles.cpp`, 0xfaa60;
  every hit on a surface is one), the unit's aiming rate
  (`unit_object_type.cpp`) and 0x161cd0's approach test; not measured.
  The fix belongs to the game source (set the two at start-up, as
  `unknown_0bfd20.cpp` sets `g_547638` and `g_547634`) and is not made
  here. It is on main since round 239's base: `unknown_11d180.cpp` sets
  both at start-up, as retail does (0x376f54 and 0x376f74).
- The 5-seat vehicles on map E are ones their driver fires: the driver's
  seat has the gunner's flag too, so 0x248 and 0x24c hold the same unit,
  and the other four seats ride along. Their weapon points where the
  vehicle points, not where the player aims: in one cycle the shots went
  2 to 6 degrees off the vehicle's heading, 9 to 10 degrees up (the
  vehicle stood nose up), and passed over both players 8 ahead; with the
  others an eighth of a turn off its forward they did not go near them.
  In the one cycle where such a vehicle hit, a client's stick (it still
  walks its player) turned and drove the vehicle toward them. The 5-seat
  vehicle on map D is of the same kind and stood level; it killed in
  all but one of its cycles in round 238 (the miss had the targets an
  eighth of a turn off its heading).

Round 237's runs, the scratch copy with stops 5 and 6, 100 to 160 s in
the map, one game: map A (3 kills in 3 cycles, twice; with three
machines 4 in 4), map B (3 in 3), map C (3 in 3), map D
(3 in 4 with the silent vehicle left out) and map E with three
machines (2 hurt in 5, one a shield down to 0.80). Every client saw
every hurt the host saw. In every run the second cycle's shooter, a
client's player, hurt the host's player: its trigger reached the host
through the game's networking. No run made an SSE fix-up.
Round 238's runs, the same scratch copy with the final test, 100 to 160
s in the map, one game: map A (3 kills in 3 cycles, twice), map D (3
in 4; the turret with no clear way out, whose aim the zero pi pins, is
left out after its cycle) and map E with three machines (3 in 5; the
platform turret and a 5-seat vehicle, with no clear way out, are left
out after theirs). Every client saw every hurt the host saw, and no
fire run made an SSE fix-up. On a second scratch copy with `g_5476c4`
set to pi, map D's turrets aim where they are told, and with the first
of them left out from the start, map D gave 4 hurt in 4.
Round 239's runs, the scratch copy with stops 5 and 6 (main now sets pi
and 2 pi at start-up), 100 to 160 s in the map, one game. With the
farther places alone: map D 4 hurt in 4 (twice; the leaning turret that
hurt nobody in round 238 killed from 12) and map E with three machines
4 in 5 (four runs; the platform turret hurt from 12 in each, and the
vehicle its driver fires hurt from 12 in its first cycle and found no
clear way in its second). With the pair moved sideways too, the final
test: map E 5 in 5 (three runs, the same each time: every vehicle hurt
someone and none was left out), map D 4 in 4 (twice), map A 3 in 3
(three times), map B 3 in 3 and map C 3 in 3. Every client saw every hurt the host saw.

What round 239 found (scratch prints, not kept in the test):

- **The vehicle its driver fires on map E** (5 seats). In the cycle with
  no clear way, its shots (9 degrees up, its nose 4 degrees down) all hit
  the level at one place 6.5 ahead of it, a little to the right of its
  forward. The line test found the same place stopping the line to the
  right-hand target (at 12 and at 16), and the left-hand one clear. With
  the pair moved 2 to the side, the test finds a clear way at 8 for
  every vehicle on map E, and each of them kills.
- **Projectile impacts with and without pi.** A print in
  `function_faa60` (0xfaa60) on two copies, one as main has it and one
  without the start-up values of `g_5476c4` and `g_5476c8`, over map D
  and map E (`--actions 4`) and map A (`--actions 4`, and `--actions 3`
  with its shots and grenades): 1,892 impacts on the hosts of the four
  pairs, of 7 projectile kinds.
  With pi, the angle helper (0x11ce20) gives 1.58 to 3.08 radians for
  every impact (the path meets the surface's normal at an obtuse angle),
  and the impact angle the response test reads (that less pi/2) is 0.01
  to 1.51. Without pi the helper gives -1.54 to -0.08 and the impact
  angle -3.12 to -1.65, for every impact. None of the material
  responses these impacts met has angle bounds (both 0, which the test
  skips), and none scales its effects by the angle (all by damage), so
  the response taken and the effects' scale do not depend on it here;
  paired runs differ only in where the shots land. A response with an
  angle window (a ricochet range) would never open without pi, and one
  that scales its effects by the angle would scale them to 0. The
  measured difference pi makes is the aim: map D's leaning turret,
  placed at 12, put 61 shots into the level without it, and 8 into its
  target (a kill) with it.

`--voice` (round 240) is the voice between the machines, the one family of
calls a system link game uses that the port still answered as offline.
Every copy has the scripted headset on its first port (above, "The native
families"), so the frames are numbered and a copy can count what it
heard. The test then runs two parts:

- **The lobby.** Once every member is in, the host waits until its game
  counts them all as connected. Every copy then waits until its own game
  has every member's player among its voice players, its own among them
  (`voice_get_player_mask`, 0x54b10; on a lossy link a client's game gets
  the session's updates later), and each client says so with a file;
  once all have, the host writes "voice-lobby", and every copy talks for
  4 s at once, then listens 1.5 s more. Each copy must
  hear more than nine in ten of every other member's frames, none of
  them changed; the game must take its own player as talking and every
  other one as talking too (`function_53750`, 0x53750, the test behind the
  game's talker marks), and nobody a second after the talk. The wait is
  the game's own rule: a machine sends voice only to the members its own
  member's record counts as connected (the mask
  `voice_get_current_member_value` reads, the routing's eligible members
  in `function_565c0`, 0x565c0), and the host's record gets them about 1.8 s
  after the last join. Before this wait the test talked 1.5 s after the
  join, and nobody but the host heard the first 9 to 16 frames of anyone:
  the host sent its own to nobody and passed the others' on to nobody.
- **Voice mail** (round 241), on the host after the lobby's talk: the
  game's own calls in the order the voice message screen makes them
  (`unknown_2c8f36.cpp`). The port takes the voice mail mode 3
  (`voice_set_port_mode`), the game records into a buffer of the
  message's size (`voice_record_voice_mail`) while the headset talks for
  1.5 s, stops as the screen stops (`voice_mail_stop_if_present`, then
  its wait on `voice_mail_is_active`), and must then have the time and
  size of what was recorded and a message the send list takes
  (`voice_data_is_wave`). It plays the message (`voice_play_voice_mail`),
  and the port's headset must play every frame in order and the game see
  the play end; a second play is stopped part of the way
  (`voice_mail_stop`), and the port gets its mode back.
- **The map.** The players take turns of 8 s of game time in the order of
  their slots, the same on every copy by the game's tick count; the
  turn's player talks from 1 to 5 s of its turn. In a map the game sends a
  talker's frames only to the players near it: `function_57080`
  (0x57080) takes everyone within the hud globals' motion sensor range
  (`g_510c94`, 8) and 1.5 more of the talker's unit, or of its body while
  it has no unit. So after the walk the gamepads rest, and when a turn
  begins the host places the other players (the vehicle tries' calls that
  move a unit): in the first round where they are, in the second 1 inside
  that 9.5, in the third 1 outside it, and so on. The place is on level
  ground (no drop of more than 0.35 within 0.4, or the player put there
  stands with its middle over the drop), in any of sixteen directions,
  and 1.5 or 3 farther from the edge when no direction has any there.
  Since round 256 a place is also at least 2 from every other player
  and from the places given before it in the turn, and outside the
  map's kill volumes, and every copy's walk before the turns keeps off
  drops (both above, "The host files in SSE2, and the voice turns' walk
  and places"). A
  copy must hear more than nine in ten frames of a talker that stays
  inside, take it as talking for more than half of them, and hear nothing
  of one that stays outside; a second after a talk the game must take its
  talker as quiet. The distance is measured on each copy from the same
  objects the game uses. With `--actions` nobody is placed, and the
  distances are what the play makes of them.

Round 240's runs, the scratch copy with stops 5 and 6 and the final
test, one game of 62 s in the map for two machines, 85 for three and 110
for four: the default map with two, three and four machines, a team
game, two games in a row, and maps B (three machines), C, D and E. Every
copy passed every check (42 on the host and 41 on a client; 67 and 69
for the two games). In the lobby every member heard every other one
whole, 199 of 199 frames, on two, three and four machines. In the map
all 42 turns with the talker inside its reach (7.0 to 8.5 away) were
heard whole, and all 71 with it outside (from 10.4 away) were silent,
the game's talker mark agreeing each time. With the varied actions and
with the vehicle fire (`--actions 3` and `--actions 4` with `--voice`)
the same held of the turns the play left on one side.

- With three and four machines a client hears the other clients through
  the host: the game's routing sends to some members itself and leaves
  the rest to a relay. When everyone talks at once in the lobby, 2 to 7
  of a client's 199 relayed frames came after a later one (up to 7
  numbers and 84 ms behind); none was lost or changed, and in the map
  none came out of order. Since round 241 the engine puts them back in
  order (above, "The voice frames' order"), each copy prints for each
  talker how many frames the engine held for an earlier one, and the
  test checks that every frame plays in its talker's order, in the lobby
  and in the map.
- How much the game's network carries, measured on a scratch copy with
  the scripted headset's frame every 10 ms and every 5 ms instead of 20:
  at 10 ms (100 frames of 10 bytes a second, 8 kbit/s) every frame
  arrived, in the lobby and in the map. At 5 ms the map still carried
  every frame, 793 of 793 a turn, but the lobby only 91 of 796: it sends
  about 12 times a second, so more than 15 frames come between two sends
  and the channel's queue empties itself (`voice_channel_add_packet`,
  0x55b40). A codec may use two frames for each 20 ms, and not four.
- The game measures from a player's body while it has no unit, so a
  player that died close by is still heard until it comes back somewhere
  else.

`--speak FILE` (round 242) is sound through the whole game: every copy has
the sound headset, and in the lobby the host speaks the file (16-bit
samples, one channel, 8,000 a second). Each client writes what its
earpiece plays to `heard.wav` in its own folder, and the script compares
how loud the two are every 20 ms: they must follow each other at 0.85 of
1 or better. Speech of 4 s reached each of two clients at 0.97, and at
0.97 and 0.98 over the worse link below (50 ms, 20 ms, 10 in a thousand).

A file of 20 seconds or more (five minutes at most) is judged in parts of
ten seconds, each at its own place. The earpiece's queue may make a pause
between words a little longer or shorter, and that moves everything after
it, so one place for a whole long file fits no part of it well. A passage
of 167 s (round 243) reached two clients whole, all 8,244 frames the
microphone gave and none given up, at 0.97 and 0.98 of 1 in its parts;
the codec alone gives 0.99. The parts sat up to 60 ms apart, and with one
place for the whole file the numbers were 0.87 to 0.93.

The sound headset was also run against the host's real client library,
outside the game: a sound server started for the test alone, with two
dummy devices and no hardware, played the speech into the microphone's
stream and recorded what the earpiece's played. It came back at 0.96,
with frames only while the speech lasted. The Windows build was run the
same way under Wine (round 243), through Wine's own wave devices on that
sound server: 0.91 to 0.98 over five runs, with 211 to 214 frames. The
POSIX build gave 0.90 to 0.97 beside it, on the same busy machine.

`--lag D,J,L` (round 242) puts every copy on a worse link
(`PORT_ONLINE_LAG`, below). The game's own checks stay the same, and hold:

| Link (delay, jitter, loss) | What ran |
| --- | --- |
| 50, 20, 10 | the default test (two games); four machines talking; sound; the host going; a client that comes late |
| 0, 60, 20 and 20, 60, 20 | two and three machines talking |
| 100, 50, 50 | two machines, the walk |

With everyone talking in the lobby on four machines, 194 to 200 of each
talker's 200 frames were heard, and every one played in its order.

`--vanish client` and `--vanish host` (round 242) end a copy's program
without a word after its frames in the map, as when a console is switched
off. Nothing in the port tells the others; they find out by the game's
own timeouts.

- **A client goes.** The others leave it out of the session after about
  22 s, play on, and end the game as usual.
- **Only one player is left.** The game itself ends the game: its finish
  countdown (`game_finish`, 210 ticks) starts when the other is left out.
- **The host goes.** The clients' world stops about 10 s after it went.
  At 22 s their session takes the host for gone and looks for a new one,
  and about 40 s after it went the first client is the host (session
  state 5) and the other one its client. Both then play on from where the
  world stopped, and the new host ends the game. The other client begins
  its game anew to join the new host's world (0x687b0 calls 0x18e700, the
  game's own restart), so its game clock starts over from 0 while the
  world's block numbers go on.

`--late` (round 242, with two or three clients) has the last client join when
the others are in the game already. The game's own search lists a session
whose game is on, and the join, the map's load and the player's spawn are
the game's: the late client is a member 0.1 s after it asks, in the map
after 9 s and has a unit 1 s later. The host sends it the world as it is
before the blocks go on. Its ticks and its blocks count from 0, so the
test compares its samples with the host's by the machine's clock (the
wall clock, which Windows and POSIX copies read alike; see "The whole
game as a Windows program"): every player was within 0.07 of where the host has it in every sample (0.15 on
four machines over the worse link), and its own walk and the host's the
same on both.

- A signed-in player with no gamepad when the map is loaded gets the
  game's message for that (screen 8), which takes the gamepad's presses
  until it is answered. So a copy plugs its gamepad in as its map is
  loaded; the first form of the test did it 1 s later, and the late
  player stood still.

Where they stop, in order (rounds 228 to 235). The game source's fixes
for stops 2, 7 and 8 are on main (as game-build changes, or changes the
checker's listings do not see); stops 5 and 6 were answered only in a
scratch copy of the tree, so on main's tree the game test stopped at 5 or
6 in its first frames in a map. Since round 252 neither needs that copy:
the test linked with link.py's stand-in for stop 5 (rounds 252 to 261;
the game source answers it itself now), and the port's loader
reads stop 6's start-up values from the player's executable
(`HALO2_PORT_XBE`). With both, the test passes on main's tree with the
game source as it is (round 252's C2). Stop 9 is retail's own behaviour with a
gamepad that does nothing at all; the test now moves the stick after
each jump. Stop 10 is written as a patch for the game source's owner;
since round 236 the test also answers it on the port's side, with the
game source as it is: a copy makes the faulting aligned SSE moves
unaligned and goes on (`--no-sse-fixup` leaves that out, and then, with
stops 5 and 6 answered and that patch not on main, `--actions 3` stops
there on a map with vehicles).

- **B. The host's connections** (`c_entry_table`'s five front slots) is on
  main, with **3** (`g_502430`'s 16-byte alignment) and **4** (the contact
  listener's `slot_1` argument). With them the game's own clients work,
  and the test's own-client stand-in is gone.
- **2. The host's player motion** (the game source, the physics library's
  capsule). The capsule that 0x2de0a0 builds (`c_z_capsule_temp`,
  `include/unknown_0a9f20.h`) declares 5 virtual slots, but retail's
  table for it (0x455458) has the 16 of `c_part_c`
  (`include/physics_part_tables.h`); the placed shape's constructor
  (0x312800) calls slot 5, the shape's type, and the host calls address
  0 in its first frames in the map. Round 233 wrote the change as two
  patches (the stack capsule and the heap capsule that 0x2de750 builds
  with the same table); they are on main now, inside `#if GAME_BUILD`
  (below).
- **5. The physics solver's scratch area** (the game source):
  `function_31c100` writes through `g_484b38`, which retail's start-up
  makes through a registration (record 0x466dd8, create function
  0x3724b0) that the source did not have; in some runs. The game source
  has that registration now (inside its `#if GAME_BUILD` block, on main
  since 2026-12-16), link.py's stand-in for it is retired, and since
  round 262 the test asks for none.
- **6. The physics solver's licence check** (a decision for the
  maintainers): the solver (0x31c940) checks it once, and
  `function_31c7d0` reads the licence data the source leaves out on
  purpose (null); both copies stop there in some runs.
- **7. The players fall through the level's ground** (both copies, every
  run). Found in round 232: the cause is a type in the game source that
  Microsoft's compiler and the port's compiler read differently. The fix
  is the game source's and is on main (below); nothing in the port's
  runtime or layouts is wrong, and the port's compiler has no switch for
  it.
- **8. Four pair agents with one-slot tables** (the game source, the
  physics library; found in round 233 on two multiplayer maps). The
  library makes an agent for each pair of shapes that may touch; every
  agent's table has 8 slots in retail, and four of the agent types the
  source creates declare only the destructor (below). The host faults in
  its first frames on one of them; both copies fault about 12 s into a
  game on the other. Written as a patch in round 233; on main now.
- **9. A player hangs at the top of a jump** (found in round 233,
  answered in round 234; not a gap in the port or the game source). A
  standing jump by a player whose gamepad does nothing else can stop
  three frames past its top and stay there until that player's stick
  moves. Each machine that simulates the player stops it on its own, at
  the same step of the jump: the physics library puts the player's
  island to sleep there, by retail's own code and constants (below). The
  test's step after each jump wakes it, as a person's thumb would.
- **10. A ray through a vehicle's shape tree** (the game source, the
  physics library; found in round 235 with `--actions 3`). When a player
  stands beside a vehicle, every copy faults in the next tick: the ray
  cast over a shape tree builds a leaf's shape in a `char` buffer on the
  stack, the shape holds SSE vectors, and the buffer is not declared
  aligned (below). Written as a patch in round 235.

### Stops 2 and 8: tables the source declares too short

Both stops are the same kind of gap: a class whose table of virtual
functions has more slots in retail than the game source declares. A
build from source then ends the table early, and a call of a later slot
reads whatever follows it. The checker does not see it, because the
functions that store the table's address match either way.

Round 233 wrote both as patches with their evidence (retail's table
entry by entry, who stores it, which matched functions the change
touches, and what was checked); machine 3 applied them to main after a
full check and a game build, as one change:

- `stop2-capsule.patch`: `c_z_capsule_temp` (0x2de0a0), 16 slots.
- `stop2-heap-capsule.patch`: `two_point_2de750` (0x2de750, created by
  0x2df320), the same table.
- `stop8-pair-agents.patch`: `bounded_2e9530` (created by 0x2e9620, table
  0x412a98), `bounded_2fb0f0` (0x2fb0f0, 0x412fb0), `indexed_2f28b0`
  (0x2f28b0, 0x412df0, the agent of two capsules) and `pair_2ed810`
  (0x2ed8b0, 0x412be4), 8 slots each. Every entry of the four tables is a
  matched function the source already has; each new slot hands the call
  to it.

Every added line sits inside `#if GAME_BUILD`, so the checker's build
compiles the text it compiled before (the console compiler's listings of
the patched files are the same before and after), and the port's build,
which defines it, gets the full tables.

Round 233 also compared every table's slot count in the port's image
with retail's, pairing each class with its retail table through the
functions that store it. Of 446 tables paired, these are still shorter
in the port with stops 2 and 8 answered, and each is a place where a call
could stop the same way (none stops a run of the game test today):

| Class (source) | Retail's table | Slots: retail, port | Stored by |
| --- | --- | --- | --- |
| `radius_only_2deff0` (a sphere made in code) | 0x455418 | 16, 1 | 0x2def90, 0x2deff0 |
| `triangle_2fcaf0` (a triangle made in code) | 0x455e78 | 16, 2 | 0x2fcaf0 |
| `placed_child_2dec70` (a placed child shape) | 0x4553f0 | 10, 1 | 0x2de890, 0x2dec70 |
| `memory_stream_2d9f00` | 0x411eac | 7, 1 | 0x2d9e40, 0x2d9f00, 0x2d9f80 |
| `listeners_30d1b0`'s `part_a_30d250` part | 0x4138dc | 5, 1 | 0x30d1b0, 0x3101c0 |
| `second_30c4b0` | 0x45a78c | 3, 2 | 0x277840, 0x2dacf0, 0x30c4b0 |
| `first_hit_2eded0` | 0x412980 | 2, 1 | 0x2e6780 and five more |
| `flipped_collector_2ec580` | 0x412978 | 2, 1 | 0x2e6a20 and five more |
| `nearest_2edf30` | 0x412970 | 2, 1 | 0x2e67e0 and five more |
| `c_network_page_allocator` | 0x454980 | 16, 14 | 0x81780 |

Round 235 wrote the first three rows as patches of the same form as
stops 2 and 8 (`shape-sphere.patch`, `shape-triangle.patch`,
`shape-placed-child.patch`; for the game source's owner, not on main
yet): every missing slot is a matched function of the class whose table
retail's entries come from, added inside `#if GAME_BUILD`. No run builds
one of the three today: each is made only by the first entry of a class
operations table (0x412508, 0x412550, 0x413264) that start-up
registers, and nothing in the source reads that entry. A scratch check
that builds each shape through its creator and calls every slot passes
with the patches and faults at the first call of slot 5 without them.
The audit again, in round 235: 441 tables paired, 15 shorter in the port
before the three patches and 12 after.

The base tables 0x4553c8 (10 slots) and 0x455388 (16) are also declared
short by several base classes (`shape_2de750`, `radius_shape_2de750`,
`c_shape_reference_base`, `radius_base_2dbfc0`); a base's table is
overwritten by the derived constructor before any call, so those matter
only while an object is being built. `c_network_page_allocator` is the
port's own replacement of a library class and is not called through the
two slots it lacks.

### Stop 10: a shape built in a stack buffer that is not aligned

Seen in round 235 on a map with vehicles, in the first tick after the
host put the two players beside two of them (24 s into the game): the
host and the client both report signal 11 with fault address 0 inside
`c_child_transform::function_2deb20` (0x2deb20), at an aligned SSE read
(`movaps`) of the transform's fourth column through a pointer that ends
in 0xb. An aligned read of a misaligned address is what faults there;
the report's address 0 is how the system reports that fault, not a null
pointer.

The object sits on the stack. A vehicle's ray
(`c_bounded_query_world::function_182800`, 0x182800, then `cast_ray`,
0x30b130) reaches a body whose shape is a tree; the reporting cast over
the tree (`class_2df670::function_301800`, 0x301800, then
`function_3009e0`, 0x3009e0) asks the shape for each leaf's shape, which
is built in the caller's buffer (here a `c_child_transform`), and calls
that leaf's cast. The buffer is `char buffer[0x100]`. Microsoft's
compiler happens to place it on a 16-byte boundary in that frame; the
port's compiler owes a `char` array no alignment and put it on an odd
address. The library's other shape buffers (nineteen declarations in seven
files) are all declared `__declspec(align(16)) char buffer[0x100]`; two
are not, this one and the same buffer in the swept cast over a tree
(0x301a60, not reached by any run yet).

`stop10-shape-buffers.patch` (round 235, for the game source's owner)
adds the alignment to both declarations and nothing else. The console
compiler's listings of the two files are the same before and after, but
for the source line they quote, so the change needs no guard. With it in
the scratch copy the same run goes on: both players take their seats,
drive and leave.

The port's fault report prints a misaligned SSE read as "signal 11,
address (nil)". Look at the instruction and its base register before
taking such a report for a null pointer.

**The port's side (round 236).** What was tried, with the game source
unchanged:

- *A stack realignment option* (`-mstackrealign`, `-mstack-alignment=16`)
  cannot help. `function_3009e0`'s frame is already realigned on entry
  (`and $-16, %esp`, for its 16-byte locals), and the port's compiler
  gives the buffer an alignment of 1 (`alloca [256 x i8], align 1`) and
  puts it at 0x17b from the realigned stack pointer, so its address
  always ends in 0xb. Only the 64-bit x86 targets align a local array of
  16 bytes or more (their ABI's rule); no 32-bit target does, no compiler
  option sets it, and `#pragma clang attribute` refuses `aligned`.
  `port/link.py` has no flags or forced headers for single files.
- *`-fmax-type-align=8`* (through `port/link.py --flag`) tells the
  compiler not to assume more than 8-byte alignment through a pointer to
  a type whose alignment is not written in its declaration. It changes
  1401 `movaps` into `movups` in the image and nothing else (the same
  size, addresses and data). The run then gets one step further and
  faults in `rotate_2da450`, called by `s_extent_transform::compose`
  with the child's transform cast to `__m128 const *`: `__m128` is
  declared aligned (port/compat/xmmintrin.h), so reads through it keep
  their aligned moves. `c_vertex_shape` reads its own vertices the same
  way. Not enough on its own.
- *A fix-up in the fault handler* answers it. `system_link_test_host.c`
  takes the general protection fault (SIGSEGV, `SI_KERNEL`, no
  address), and when the instruction is an aligned SSE move (`movaps`,
  `movapd`, `movdqa`, the non-temporal stores) and its address is not on
  a 16-byte boundary, it makes the move itself with the XMM register in
  the signal frame and the copy goes on after the instruction. Each
  place is reported once with its callers (`fixups.txt` beside the
  copy's `output.txt`, named by the script), with the count at the end.
  The memory is read and written with `process_vm_readv` and
  `process_vm_writev` on the process itself, so a bad address is still
  reported as the fault it is. `PORT_TEST_SSE_FIXUP=0`
  (`--no-sse-fixup`) turns it off.

With the fix-up, the round's runs on a map with vehicles pass with the
game source unchanged (stops 5 and 6 aside). Every place made unaligned
is on stop 10's chain and nowhere else: 8 reads of the transform's
columns in `function_2deb20` and 6 in `rotate_2da450` through
`compose`, all from `function_182800`'s vehicle ray. A copy made from
about 300 to about 35000 such moves in 90 s in a map, by map; each takes
a few microseconds (4 to 9 us measured), so at most about 0.4% of the
copy's time. With round 235's source patch the same runs make none.

It covers this whole class of fault in the port's build. The game's
code is compiled at -O0, where the compiler reads memory into a register
with a move before it computes. The only SSE arithmetic that reads
memory in the image is the compat intrinsics, reading the copies their
callers make on their own (aligned) stack, and the port's own constants.
An optimised build would fold reads into arithmetic, which the fix-up
does not decode.

The game source's patch is still the better answer: it costs nothing at
run time, and the port's own runtime (`port/link.py`'s run image and
`port/runtime`) has no such fix-up, so the game run outside these tests
still faults there.

### Stop 9: a player hangs at the top of a jump

Seen in round 233 with `--actions 1` in 12 of 24 games of a run over
the twelve multiplayer maps, always a client's player, on the host and
on the client that owns it alike (in a four-machine run the other
clients had it land). Round 234 printed the player's physics state
every tick on both machines (a scratch build with reports from the
biped's physics callback 0xdd990, the island's sleep test 0x316b30 and
every change of a body's deactivator) and found the cause. It is
retail's own code throughout: every function below is matched but one
(0xe24f0, whose wake test is retail's, read from its bytes), and the
constants come from retail's bytes.

Which machine stops it, and when: each machine that simulates the
player stops it on its own. The owning client's copy stops it 26 ticks
after its jump (tick 340 in the narrowed script); the host, which runs
the client's jump one tick later, stops it 26 ticks after that (tick
341). Nothing about the stop passes between them; the two simulations
reach the same state at the same step of the jump.

Why:

1. Each tick the biped's physics callback (0xdd990) runs the character
   physics only if one of its rigid bodies is simulating, or it jumps
   this tick, or its object has no physics bit (`flags_c0` bit 6). At
   tick 340 the body stops simulating while it falls at 0.54 a second:
   its island has gone to sleep. From then on the callback skips the
   character physics, the object's at-rest bit (`flags_c0` bit 8,
   0x100) is set each tick by 0xbc5e0, and the player stays where it
   is.
2. The island sleeps through the library's own test (0x316b30 from the
   world's step 0x30fef0): every 0.2 s (the world's defaults, 0x3111d0)
   it asks each body's deactivator whether the body has moved, and after
   five "no" answers it puts the island to sleep. The count is not reset
   by a "yes", so once it has reached five, the next "no" sleeps the
   island at once.
3. The game gives every body its own deactivator when it adds the body
   to the world (0x1d1540: the class of 0x1d1820, table 0x455950). It
   asks the library's test only when the object is not a biped that has
   been in the air for 0.18 s (0x1d1910, 0xe5240, 0xe4050), so a jumping
   player cannot sleep. But the game also registers the library's
   island listener (0x1c2d40, when the byte at 0x47f07d is 1, as it is
   in retail): when an island sleeps it gives its bodies the library's
   shared deactivator of kind 1 (0x278da0), and when it wakes it gives
   them a new plain one of kind 2 (0x278b60 through 0x311690, the class
   of 0x314710). After a player's first rest of about a second, its body
   has the plain deactivator, and the game's check is gone.
4. The plain deactivator (0x3144b0) answers "not moved" when the body is
   within 0.01 of where it was at the last "moved" answer and has not
   turned (retail's constructor 0x314710 stores 0.01, 0.005, 0.1 and
   0.2). At the top of a standing jump, one of the six possible phases
   of the 0.2 s test puts two tests on either side of the top: in the
   narrowed script the body was at 1.9028 at one test and 1.8931 at the
   next, 0.0097 apart. That is the "no" that sleeps the island.
5. Nothing wakes it but the player's own stick. The biped's update wakes
   a body that is at rest when the biped "moves" (0xe24f0 through
   0xddfb0), but a biped in the air counts as moving only if it is not
   at rest (0xe4050 tests the at-rest bit first), so only a pushed stick
   (the control vector, 0xddfb0) does it. Aiming does not: the body does
   not turn with the player's aim.

Why only a client's player: the test's client stick is pushed for a
second and let go for a second, so the client's player rests long
enough to sleep once and get the plain deactivator before the actions
begin; the host's stick never rests during the walk, so the host's
player still has the game's deactivator when it jumps. Why a third
machine sees it land: its copy of that player has its own history of
sleeps, and in the runs read it still had the game's deactivator (not
checked frame by frame).

Checks, each with the narrowed script (only the client jumps, half a
second after its stick is let go, one game on one map, the gamepads
doing nothing else):

| Run | Result |
| --- | --- |
| as main's code has it (with stops 5 and 6 answered) | hangs in 2 of 3 runs, at tick 340 (client) and 341 (host); in the third the player spawned elsewhere and its jump was cut short four ticks before the top |
| the island listener left out (the byte at 0x47f07d set to 0, scratch only) | lands in 4 of 4; at the same test (tick 340, count at five) the game's deactivator answers "moved" |
| the client's left stick also pushed for 0.3 s at 3 s | hangs in 3 of 4 at tick 340 and falls in each as soon as the stick moves (tick 388); the fourth did not hang |
| the client's right stick also turning the player all the time | hangs at tick 340 (1 run), as without it |

By the code, then, a person playing the console would see it only by
jumping in place with both thumbs off the sticks, once the player has
stood still for a second since it spawned, at one of six moments; the
first touch of the stick ends it (not tried on a console). The test's
gamepad is that still, so `--actions 1` now steps forward and back for
0.15 s each a second and a half after each jump starts; the hang check
stays, and a player still hanging at the end is one its own stick did
not wake.

### Stop 7: where the contact is lost, and the fix

What the game expects holds all the way down to one byte. Each tick the
narrow phase (0x317950) runs the pair of a unit's body and the level's
body through the welding agent (0x2fa2f0). The agent asks the level's
tree for the polygons near the unit and gets the right ones: for a unit
0.06 above a flat floor polygon of seven corners, that polygon, with its
corners where the level has them. The unit's shape is a swept shape
(`c_2dbfc0`, type 23) around a capsule (`c_part_c`: ends at 0.175 and
0.55 above the unit's origin, radius 0.175), and both answer the
support and corner queries right. The contact listener and its
registration on each unit are retail's (round 231). The contact is lost
in the convex pair's closest-point search (`convex_pair_2dae40`
0x2daf70, the search 0x3048a0), which answers that pair with a distance
of 1.32 and a sideways direction. The pair keeps that answer as its
separation and skips the search on the next ticks, while the unit falls
through the polygon.

The search goes wrong because of how its state starts.
`pair_state_2fefd0::start` (0x2fefd0) and `function_2ff0c0` (0x2ff0c0),
both in `src/unknown_2fefd0.cpp`, store each shape's corner limit for
the search: the answer of the shape's slot 15, which is 1 for a sphere,
2 for a capsule, 3 for a triangle and -1 (no limit) for a box, a hull,
the swept shape and the level's polygons. That file's view of the shape
class declares slot 15 as returning `bool`, and keeps the two answers in
a `bool` and an `unsigned char`. Retail stores the callee's low byte as
it is (`mov byte ptr [esi + 0xa], al` at 0x2ff0a7, and `[esi + 0xb]` at
0x2ff0b2), and Microsoft's compiler builds exactly that from this
source. The port's compiler reads a `bool` by its lowest bit, so -1
becomes 1 (and a capsule's 2 becomes 0). With a limit of 1 on both sides
the search compares one corner of the capsule with one corner of the
polygon and never takes a second corner of either. The few contacts
round 231 counted were corner against corner.

The fix (on main since round 233's batch; the physics library file
`src/unknown_2fefd0.cpp`, both functions matched): declare slot 15 in
that view with the type
the shape classes give it, a count (`signed char` there, or `long` as
`include/physics_part_tables.h` has it with the conversion written out),
and make `first_flag` and `second_flag` signed bytes, which is how the
search reads them (`counts[10]` and `counts[11]` in
`src/unknown_303110.cpp`). `include/convex_pair_2ee2e0.h` has a second
copy of the structure with the same two fields. Checked in a scratch
copy: with slot 15 as `signed char` and both fields `signed char`, the
console compiler's listings of both functions are the same as before,
line for line (84 and 102 lines, with retail's two byte stores; the file
is built without link-time code generation, `/GL-`). The full check has
to confirm it, as for any change to the game source.

With that change in a scratch copy (and stops 2, 5 and 6 answered there
too), units stand and walk. In a minute in the map the host's player
walks 78.7 across, all of it on the ground, each player keeps its one
unit, and the client has both players within 0.25 of the host's path at
every sample (1798 and 1797 samples, the farthest 0.056). The whole
test passes: menu 3 of 3, host 20 of 20, client 19 of 19.

The same hazard holds for any `bool` in the game source that carries a
byte other than 0 or 1: Microsoft's compiler copies and tests the whole
byte, the port's compiler only its lowest bit. Three more places are
known (round 232), none of them a stop yet:

- `class_3115a0::function_3115a0` (0x3115a0, `src/unknown_311570.cpp`)
  copies a body's motion kind (slot 6 of its motion: 4 to 7) into a
  description's byte through a view that declares slot 6 as `bool`
  (`include/motion_description_3115a0.h`); retail stores the byte whole
  (`mov byte ptr [edi + 0xb4], al` at 0x3115e5). Found by reading; the
  test's host and client do not reach it (a print there in a scratch
  build showed nothing in a run). With slot 6 as `signed char` the
  console compiler's listing of the function is the same as before,
  line for line (66 lines); main now declares it `char`.
- `function_18bf90` (0x18bf90, `src/unknown_18c250.cpp`) tests a sound
  slot's `active` field, a `bool` that holds 255 in the test's runs, and
  `function_126bd0` (0x126bd0, `src/unknown_124f90.cpp`) tests a sound
  definition's `has_pitch_ranges`, a `bool` that holds 3. Both values
  are odd, so both tests come out as retail's; an even value would not.
  A build of the test with the compiler's check of `bool` values
  (`-fsanitize=bool`, scratch only) found these two and no other in a
  run of all three copies.

### The host's moves of a client's player (round 237)

Round 235's first seat tries once saw the host's short moves of a
client's player not hold: the unit was back at its old place in the next
frame. Round 237 measured it with a scratch-only cycle (not kept in the
test): from the walk's end, every three seconds the host moved each
standing player along x with the calls the seat tries use, the gamepads
still, and both copies wrote where each unit was 1 to 60 ticks later
(map A, two machines, two runs of one game, 24 moves of the
client's player).

- The host keeps a move of a client's player only when the new place is
  more than 2 from where that client has its player. Every move to a
  place within 2 of it (0.3 to 1.98, and the moves back towards it) was
  undone by the next tick: on the host the unit was back where the client
  had it, and on the client it never moved. Moves of 2.02 to 12 held on
  the host. The host's own player held every move.
- A unit put 0.3 up and moved 2.0 held for ten ticks and then went back
  once it had dropped to within 2.
- The client follows the host only for longer moves. With the unit put
  0.3 up, it followed moves of 3 to 12 within a tick. With it put 0.05
  up, it did not follow moves of 2.05, 2.5 or 2.8, and the two copies had
  the player 2 to 2.6 apart for two seconds and more. That lasted until
  the host's next move, back within 2 of the client's place, which the
  host gave up again.
- So the client's machine owns its own player's movement: the host takes
  the client's place for that unit while it is within 2 of the host's.
  This is the game's own networking; the port changes nothing in it.
- Where the game keeps the 2 and the 3 (round 238): both are in the code
  that picks how an object follows a position from another machine,
  `function_a9f70` (0xa9f70, `src/unknown_0a9f20.cpp`). A client sends its
  player's motion (the controlled unit's place, forward, up and
  velocities, or those of the vehicle it drives: `function_828b0`,
  0x828b0) with each of its actions (`function_847d0`, 0x847d0,
  `set_data720`). The host takes it from the client's view
  (`function_69110`, 0x69110) and applies it (`function_82980`, 0x82980)
  with 0xa9f70 in mode 2: farther than 2 from the host's place for a
  biped (5 for a vehicle) and it is ignored, so the host's place stands;
  nearer and the unit is put where the client has it (within the near
  distance, 0.2, or 0.8 or 1.5 for a unit `function_aa970` picks out,
  a biped, vehicle or crate is left to its physics instead: selection 2
  in the source's comment on 0xa9f70). A client applies the host's update of an object
  (`function_a6430`, 0xa6430) in mode 1 when the object is its own
  player's unit or the vehicle that player drives (`function_a76b0`,
  0xa76b0) and mode 0 otherwise. In mode 1 it takes the host's place
  only when that is farther than 3 for a biped (8 for a vehicle); mode 0
  puts the object there whenever it is farther than the near distance.
- Round 238 checked the thresholds with the same scratch cycle, the unit
  put 0.05 up (map A, two machines). The host kept moves of 2.1, 2.9,
  2.95, 3.05 and 3.1 and gave up moves of 1.0 and 1.9, and moves that
  ended within 2 of the client's place. The client followed the moves
  of 3.05 and 3.1 within a tick, and not those of 2.1, 2.9 and 2.95.
  Those left the copies 2.1 to 2.9 apart until the next move.
- For the tests: a move of a client's player must be longer than 3
  to hold on both copies (and a move of a vehicle a client drives longer
  than 8). The seat tries (round 235's second form) put
  each try at another vehicle, a long way off; the vehicle fire puts the
  others 8 from a vehicle.

### The swept cast over a tree: not reached (round 237)

Stop 10's second buffer is in the swept cast over a tree
(`class_301a60::function_301a60`, 0x301a60, from the walker 0x3028c0
that `function_2eb670`, 0x2eb670, starts: the linear-cast handler the
library registers for a shape against a tree, type 19). Round 237 put
scratch counters at that handler and at the world's own shape cast
(`cast_volume_30b810::function_30b810`, 0x30b810: a placed shape cast
along a path, each overlapping body handed to the table's linear-cast
handler). In five games of 60 s with `--actions 3` (map A twice,
map B, map E, map C; walks, shots, grenades, seats, drives)
neither ran once on either copy. Round 236 had it that the walker runs;
these counters found no call. Nothing in these games casts a shape along
a path, so no run of these tests reaches that buffer. If one does, the
fix-up covers its moves, which are the same kind as stop 10's. Round
235's patch aligns that buffer too.

Round 238 read the source for anything that could start such a cast. The
library's table of linear-cast handlers (at 0x318c in its dispatcher,
32 by 32) is called from the handlers in that table themselves (the
nested shapes: `function_2e63a0`'s file, `unknown_2e6d40.cpp`,
`function_2ea640`, `function_2ec020`, `unknown_2ecc80.cpp` and 0x301a60's
own leaf step) and from one entry point: the contact volume's virtual
`cast_bodies` (0x30b810).
Nothing in `src/` calls it: the game's own uses of the volume
(`function_183910`, 0x183910; `function_1c5210`, 0x1c5210;
`s_havok_component::function_1d48f0`, 0x1d48f0;
`s_havok_component::function_1d5120`, 0x1d5120) build it, place it and
ask its closest-point query (`query`), and 0x183910 calls the
dispatcher's closest-point table (0x218c) directly. So in the port's
image no game action casts a shape along a path, and 0x301a60 is
reached by nothing; if retail has a caller, it is among the library's
functions the source does not have yet (none of them is in the image).

## Settings

Read from the environment at the first networking call, and again each
time the secure layer starts up:

- `PORT_ONLINE_ADDRESS`: the host's IPv4 address to use, in dotted form,
  or `off` for none (the link stays down). Without it, the port takes the
  address of an interface that is up and running and is not the loopback
  one: one that can broadcast before one that cannot (the search for
  games is a broadcast, which a private network's tunnel does not carry),
  then the one the system sends to far hosts from, then one whose address
  was given before one that gave itself its own. It looks again at most
  once a second. "When the network goes away" below says when the address
  changes.
- `PORT_ONLINE_PORT_BASE`: added to every datagram port the game uses
  (its ports 1000 to 1006 are below the ports any program may take), and
  to the port's own QoS port, 1002. 30000 by default, so the game's ports
  are 31000 to 31006 on the host.
  Copies of the port that play together need the same base, unless they
  only reach each other through secure addresses, which carry the base.
  A port the host will not give (another program, or another copy with
  the same base, holds it) is printed on the standard error (round 249):
  `port online: ERROR: cannot bind the game's port 1001 (the host's
  port 31001): ...` with the host's reason. Such a copy says that there
  is no network until the port is free ("A port the copy cannot bind").
  The port's own QoS port is
  printed once a start-up. `menu_run.py` lists these lines in its
  summary.
- `PORT_ONLINE_BROADCAST`: where a broadcast goes, an IPv4 address in
  dotted form. Without it: 127.255.255.255 when the host address is a
  127 one, otherwise the broadcast address of the interface that has the
  host address (255.255.255.255 if it has none), looked up at most once a
  second.
- `PORT_ONLINE_LINK_BASES`: the bases of other copies of the port on the
  same network, a comma list (for copies on one machine, which each need
  a base of their own). A broadcast goes to each of them as well as to the
  copy's own base. Entries that are not numbers up to 65535 are skipped.
- `PORT_ONLINE_HEADSET`: the controller ports that have a headset, a
  comma list of numbers 0 to 3. Without it no port has one. The engine
  looks at it each time the game runs it, so a change (after the
  settings are read again) reaches the game as a headset put in or
  taken out.
- `PORT_ONLINE_HEADSET_MICROPHONE` and `PORT_ONLINE_HEADSET_EARPIECE`:
  either one makes the headset the sound one; the other is then silent
  if it is not set. `host` is the host's own sound, its default
  microphone or output: the sound server on a POSIX host, the wave
  devices on Windows (`pulse`, the older word, means the same on every
  host). Anything else is the name of a sound file
  (16-bit samples, one channel, 8,000 a second): the microphone's is
  spoken, the earpiece's is written. There is one of each, for the first
  port `PORT_ONLINE_HEADSET` names (port 0 without it). To talk with a
  real headset, set both to `host`.
- `PORT_ONLINE_HEADSET_LIBRARY`: the library the host's sound is reached
  through, in place of the usual one (the sound server's client library,
  or `winmm.dll` on Windows). It is for tests, which name a stand-in.
- `PORT_ONLINE_HEADSET_TALK`: `on` makes every scripted headset talk
  all the time, and a microphone that is a file speak. Without it they
  talk only while a test's `port_voice_talk` says so. The host's own
  microphone needs neither.
- `PORT_ONLINE_TRACE`: anything but empty or `0` writes a line on the
  standard error for each online service call the stand-ins record, for
  the native start-up and clean-up of the service, and for the native
  key calls (the key creation call, the key registration call, the key release call)
  and the address translation call with another console's address: the call, the
  return addresses of it and of the calls that led to it, its count and
  the time (a function's first 16 calls, then each power of two;
  `online_host.h`). `menu_run.py` sets it.
- `PORT_ONLINE_TRACE_PACKETS` (round 247): anything but empty or `0`
  writes a line on the standard error for every datagram the port sends
  or reads, and for every one the native layer drops, with the reason
  ("Why a join fails (round 247)"; the line's form is in
  `online_host.h`).
- `PORT_ONLINE_ACCOUNTS` (round 247): the machine's accounts for the
  online service's account list, gamertags separated by commas, each 1
  to 15 letters, digits and spaces. A name that does not read so is left
  out, and so is any after the first 16. Without it there are none, as
  offline ("Accounts and sign-in (round 247)").
- `PORT_ONLINE_MENU_PAD`: a file whose added lines `menu_pad.c` presses
  on a gamepad of its own (`press BUTTON HOLD`, or `tap BUTTON`: down
  for one of the game's reads of the gamepad, two for an analog button;
  `tap BUTTON BUTTON ...`: up to four in turn, the next going down at
  the read the one before is let go; `steer READS [BUTTON ...] [left X Y]
  [right X Y]`, round 268: the whole gamepad for so many reads, a later
  such line taking its place at once; `end`, round 263: the program ends
  itself, as at the host's Ctrl+C);
  `menu_run.py` sets it. Taps count the game's reads through the
  runtime's before-read call, so they are taken only with
  `HALO2_PORT_GAMEPADS=0` (no device backend); otherwise a tap is a
  0.1 s press. With that setting the count runs from the start (round
  248), and `menu_run.py` reads it for each copy's frame times.
- `PORT_ONLINE_LAG`: a worse link than the host's own, for tests:
  `DELAY,JITTER,LOSS`. The copy gets each datagram DELAY milliseconds and
  a random part of JITTER milliseconds late, so one can overtake
  another, and LOSS in a thousand not at all. With the same setting on
  every copy, the way there and back takes twice the delay. Streams are
  not touched.

## When the network goes away

The game asks every frame whether the link is up. When it is not, the
game stops its transport, which ends its session; when it is again, the
transport starts and takes this machine's address afresh. The port
answers from its look at the interfaces, once a second, and an address it
has taken stays its own for as long as it can (lane 15's rounds 255 and
256):

- While an interface that is up holds the address, it stays. With no
  session a better interface takes its place (a cable put in while a
  wireless network is used); with one, nothing does.
- When no interface holds it any more, it stays for 3 seconds longer, and
  for 10 while there is a session, counted from the first look that
  misses it. A cable out for a moment, or a wireless network that changes
  its station, then ends no game. The game's own limits decide the rest: a
  host leaves a silent machine out after about 22 seconds.
- After that the link is down for one look, about a second, so that the
  game stops its transport, and then comes up with whatever address there
  is.

"With a session" is when the game has a session's key registered
(`port_key_in_use`). It has none from the title through the profiles, the
main menu, the sign-in and the list of games. It gets one when a system
link lobby is made or joined, or an online match is, and gives it back on
the way to the main menu. A game on this machine alone has none. So in
the menus a new address is taken after 3 seconds, or at once when a
better interface comes, with nothing lost but the list of games, which
the game fills again. A run through the menus of one copy in a private
network showed both: the address changed under the sign-in screen, the
transport stopped 3.5 seconds later and started again a second after
that, with the screen as it was; the lobby made then kept its address
when the interface was given a second one.

Two copies played a system link game for an hour while one of them, the
host and the client in turn, lost its network for a second every three
minutes, 19 times in all, by the cable and by the address: every check of
both passed, and neither transport stopped. Four losses of 8 seconds ended
no game either, though the players' places differ while the network is
away. After 40 seconds the two have lost each other. On the code before
these rounds the first loss of a second threw both out.

The look costs 0.1 milliseconds once a second on Linux and 0.9 under
Wine without a session, and half of that with one, no more than the look
it replaces.

While the address is kept with no network under it, a send finds no route.
The game would close a peer's connection at the first of those, so the
port calls such a datagram lost and leaves the connection to the game's
own limits. The headset's sound server may go away and come back as well:
the headset asks for it again every two seconds, as it does on Windows.

`changing_network_test.py` and `network_away_test.py` check all this, the
second with two copies in a game. Both need private networks, which only
Linux gives, and Wine's sockets are not made in the program that asks for
them, so on Windows the same rules are checked with a made-up list of
adapters (`online_windows_test.c`).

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

## On Windows: the host side

The host side is built for Windows too (round 243): the shared part of
`online_host.c` with `online_host_windows.c`, `voice_sound.c` with
`voice_sound_windows.c`, and `voice_codec.c`. They are plain C over the
runtime's stand-in headers (`port/runtime/windows`), which give C's
library and POSIX's threads, clock and run-time loading over the system's
own calls. No Windows header is used: everything of the system's that
these files call is declared in them, under names of their own.
`port/link.py --windows --online-native` builds them and links them with
the game, and `build_test.py --windows` builds the two tests the same way.

One rule shapes the code. It is the runtime's (`port/runtime/README.md`,
"On Windows: the runtime's own names"), and it follows from how the
game's objects name these calls.

- The game calls five of its socket calls with C linkage: the sockets'
  start-up, clean-up and last error, and a socket's close and control
  call (`xtl_net.h` declares them inside `extern "C"`). To the linker each
  is `_Name@N`, the same symbol a Windows system library's import library
  defines for its own function of that name. The port's objects define
  them (`online_offline.cpp`, or `online_native.cpp` with the switch), and
  the game must get the port's.
- So the host side never imports those five. An object that imported one
  would pull the system library's member into the link beside the port's
  definition, and the link stops with a duplicate symbol.
  `online_host_windows.c`
  imports nothing of the system's socket library at all: it loads the
  library at run time (the host layer's `dlopen` and `dlsym`, which are
  the system's loader), finds each of the 16 calls it uses by name, and
  calls through pointers. The library is started once, at the first call.
- The same holds for the 41 system calls the runtime gives the game
  (files, threads, waits, the clock, the last error, memory): host code
  here imports none of them. The clock, the environment, the threads, the
  locks and the loader come from the runtime's host layer, which reaches
  the system under other names. The random source is found at run time as
  the sockets are. The wave devices' calls come from the runtime's host
  layer too (`port_host_wave_calls` in `port/runtime/host_wave.h`, since
  round 253): it loads a library once for the whole program and keeps
  it. The sound device's output loads them there as well (lane 11's
  round 257), so the two share one copy of the library: round 255's
  runs ("The sound output and the headset on one library") played a
  whole game through both at once. `voice_codec.c` only computes.

A Windows host's sockets differ from a POSIX host's in a few ways, and
the game must see none of them:

- A socket cannot be asked whether it waits, so the host part keeps the
  answer for every socket it opened.
- A read has no flag for not waiting: the socket is asked first whether
  something is there.
- A datagram longer than the room for it is an error there. Here it is
  cut off, as on a POSIX host.
- A datagram socket fails its next read, or its next send, when a datagram
  it sent could not be delivered, or was passed on by too many machines.
  The host part turns both notices off for every datagram socket (the
  second since round 301 of the runtime's lane). It passes over one that
  comes at a read all the same, and makes a send again that got one in
  place of its own answer.
- A send with no room for the moment is a send that would wait, and the
  network switched off (a cable, a sleep) or a host known to be down is no
  route: Windows has numbers of its own for these.
- A second program may bind a port another one has, and then gets a part
  of its datagrams. So a port is asked for alone before it is bound, and
  the second copy is told that the port is taken ("Ports that are taken",
  round 249). A port the game asks to share is shared, and a system that
  refuses the request binds the port as before.
- A wait on no socket at all is an error there. Here it is a pause.
- The interface list has no word for "running", and a PC often has more
  than one interface that is up: a virtual machine's network, a tunnel, a
  cable with nothing at its other end. The rule is the same on every host
  (`port_net_interface_worth` in `online_host_system.h`; "Settings"). The
  one the system sends to far hosts from is found by giving a datagram
  socket a far address, which sends nothing, and asking for its own. The
  loopback one is never taken. The broadcast address
  it gives is all ones, so the host part works it out from the mask.

The sound headset's wave devices are the default ones, opened for 8,000
samples a second of 16 bits on one channel. Four blocks of 20 ms wait at
the microphone and at most three at the earpiece, and the host part looks
every 2 ms for a block that is done.

The headset's devices can go away and come back (round 301 of the
runtime's lane): one that is pulled out, hangs or was never there is asked
for again every two seconds, and one line says so each time. Until one
opens, the microphone gives a quiet room (too quiet to be sent as
speech) and the earpiece drops what
it is given, both at the pace of their blocks. Before, the thread ended
and the headset stayed silent for the rest of the run. Blocks a device
that hangs has not given back are left to it.

`PORT_ONLINE_HEADSET_LIBRARY` names
another library with the same 13 calls, which is how the test stands in
for them. The headset needs both of the host layer's sets whole (the
seven microphone calls and the six earpiece calls); with either set short
it stays silent, as it does when the library is not there.

`online_windows_test.c` checks what a real PC does here and Wine does not
show (67 checks, run by `build_test.py --windows --wine`). Its stand-ins
answer some of the socket library's calls as Windows's public description
says it does: both notices at a read and a send, a full buffer, a network
that is off, two programs on one port, the adapters of a PC with a virtual
machine or with a private network's tunnel, no socket left, a flood of
notices at a read (anyone on the network can cause them: the read says that
nothing is there now, and the datagram behind them is read after it), and
more sockets than the 256 whose way the host code keeps (one more is refused, so a game's read never waits
by mistake). Six threads talk at once while every third call
gets a notice. The headset's devices are pulled out, hang and come back,
also with both of its threads running (`PORT_TEST_WAVE_GONE` in
`online_native_test_server.c`). The host code as it was before round 301
failed 34 of the first 51.

`build_test.py --native` checks the name rule on every build: it lists
what each host object refers to (`host-names.txt`) and fails if one of
them is a C name the game side defines. Today the host objects refer to
none of the 114. `build_test.py --windows` checks it on the Windows
objects (none of the 116), and reads each program's link map: the five
names must be the port's own, and none may be imported. Under Wine both
tests pass with either C library (103 and 324 checks, lane 15's round
256). No real Windows machine has run them: Wine's sockets do not send
the notice named above, so that path is unproven.

### The whole game as a Windows program (round 244)

The three whole-game tests run as Windows programs too, under Wine, with
`--windows`. `system_link_test.py`'s `build_windows_program` does it for
all three:

1. `port/link.py --windows --online-native` builds the whole game as a
   Windows program as well as for Linux.
2. The test is compiled with the command that build compiled
   `online_native.cpp` with for Windows (read from the tag's
   `windows/link.log`). The objects are COFF objects with Microsoft's
   names, so nothing is renamed. `system_link_test_host.c` is compiled
   the way the Windows image compiles a port C file, over the runtime's
   stand-in headers.
3. The two are linked with the Windows image's own `lld-link` command, in
   the place of the port's start-up object. Everything else is the
   image's: the port's code for Windows, the game, the Windows start-up
   and the import libraries. The test link allows no missing name, and
   no name defined twice that the image's own link does not have.

The copies run under Wine in a prefix that needs no update. Each copy
gets the start-up's time limit (`HALO2_PORT_WINDOWS_SECONDS`), so it ends
itself; the scripts never stop a Wine process. Every path a copy is
given is written as the Windows program sees it (`Z:` and the path).
Wine's sockets are the host's, so Windows copies meet on the same
loopback network as POSIX ones.

`system_link_test_host.c` has a Windows part. The pause, the clock, the
files and the environment are the same code as on a POSIX host, through
the runtime's host layer. On Windows a file another copy has open cannot
be replaced, so a rename is tried again for up to 2 s. The end is the
process's own exit, after the C library's streams are written. The fault
report is an unhandled exception filter. It writes the same lines as the
POSIX handler, plus the image's base, then hands over to the start-up's
crash report. The fix-up of aligned SSE moves is the runtime's own (a
vectored handler in every Windows image); the test's switch
`PORT_TEST_SSE_FIXUP=0` turns it off. The game test names the addresses
in a fault or a fix-up from the link's map. The host part imports only
two system calls, the same two the start-up imports.

`--mixed` runs Windows and POSIX copies side by side, both from one
`link.py --windows` build. In the system link test the host, the lone
client and the joining client are Windows programs; the client and the
joined host are POSIX ones. In the game test, `--mixed host` makes the
host (and the menu copy) the Windows program and `--mixed client` the
clients. Under Wine (round 244):

| Test | Windows copies | Result |
| --- | --- | --- |
| `system_link_test.py --windows` (either C library) | all five | 57 checks pass: the client finds the host's session and the joining client joins |
| `system_link_test.py --mixed` | host, lone client, joining client | a POSIX client finds a Windows host's session (all 0x714 bytes alike); a Windows client joins a POSIX host's |
| `online_service_test.py --windows` (either C library) | the one copy | 66 checks pass |
| `system_link_game_test.py --windows` (either C library) | the menu copy, host, client | two games and back to the lobby: 3, 41 and 44 checks; 295 ticks in the map's 10 s, as on Linux |
| the same, `--mixed host` and `--mixed client` | one side each | the same checks pass; with `--mixed host` the POSIX client had 158 of 159 and 296 of 296 samples within 0.25 of the Windows host's path in the first game, every one in the second |
| the same, `--clients 3` | four machines | 41 checks on the host, 44 on each client |
| the same, `--voice --map-seconds 62` | all | the lobby's talk and the turns in the map: heard inside the reach, silent outside (54 and 45 checks) |
| the same, `--speak` (a 4 s file) | all | the client's earpiece follows the spoken file at 0.97 |
| the same, `--lag 50,20,10`, `--actions 1`, `--vanish host`, `--late` | all | pass; after the host goes, a client becomes the session's host and ends the game |
| the same, `--late`, `--mixed client` and `--mixed host` | one side each | pass once the late samples are timed by the shared clock (below) |

In round 244 one game source file did not compile for the port: a call
of `min` that the compiler layer did not declare, so these runs used a
link made with `--flag=-Dmin(a,b)=(((a)<(b))?(a):(b))`, a
measurement-only flag. The compiler layer declares `min` and `max` now
(`port/compat/msvc.h`), and from round 246 on no run uses the flag. The
whole-game runs also used the scratch fixes for stops 5 and 6, as in
rounds 242 and 243.

The game test's late client compares its samples with the host's by the
machine's clock. Under Wine a Windows program's steady clock is the
host's raw monotonic clock, which drifts from the one POSIX programs read
(67 s apart on a machine up 64 days, the same gap the copies showed), so
a mixed late run first found no sample in common. The samples are now timed by the wall clock
(`port_link_test_shared_milliseconds`), which every copy reads alike.

## Running the tests

    python3 port/online/build_test.py                    # the port's compiler (clang, msvc-elf)
    python3 port/online/build_test.py --cc cdecl --std gnu++98
    python3 port/online/build_test.py --compiler gcc
    python3 port/online/build_test.py --tree DIR         # another checkout's layers
    python3 port/online/build_test.py --native           # the native families too
    python3 port/online/build_test.py --windows          # both tests as Windows programs: build, link, the name rule
    python3 port/online/build_test.py --windows --wine   # and run them under Wine
    python3 port/online/build_test.py --windows --wine --windows-library ucrtbase   # with the other C library

The native test sets its own settings (127.0.0.1, and a base per
process); it needs no network beyond the loopback interface.

The Windows mode always builds the native families. It needs what
`port/link.py --windows` needs: clang, `lld-link`, `llvm-dlltool`, and
Wine's 32-bit DLLs, from whose export lists it makes the import
libraries (`--windows-dlls` names their folder). Under Wine the tests
run in a prefix that needs no update, with the stand-in wave library
(`port_test_wave.dll`, built beside them). The mode starts and stops
nothing of Wine's: a test that hangs ends itself after ten minutes.
Output goes to the tag's `windows` folder.

    python3 port/online/system_link_test.py              # link the game, build, run five copies
    python3 port/online/system_link_test.py --reuse      # keep an earlier link (build/port/online-system-link)
    python3 port/online/system_link_test.py --no-join    # discovery only
    python3 port/online/system_link_test.py --windows    # the five copies as Windows programs, under Wine
    python3 port/online/system_link_test.py --mixed      # Windows and POSIX copies in the same sessions
    PORT_ONLINE_TEST_JOIN_FRAME_MS=3000 python3 port/online/system_link_test.py --reuse   # the join at 3 s a frame: it fails
    python3 port/online/online_service_test.py           # the online service past start-up (one copy)
    python3 port/online/online_service_test.py --reuse   # on the same link as the system link test
    python3 port/online/online_service_test.py --windows # as a Windows program, under Wine
    python3 port/online/system_link_game_test.py --drive-d DIR --reuse   # a system link game (the maps in DIR/maps)
    python3 port/online/system_link_game_test.py --drive-d DIR --way-in direct   # without the main menu (round 228's way)
    python3 port/online/system_link_game_test.py --drive-d DIR --map-seconds 60   # a minute in the map
    python3 port/online/system_link_game_test.py --drive-d DIR --clients 3 --actions 1   # four machines, with the buttons
    python3 port/online/system_link_game_test.py --drive-d DIR --map NAME --one-game   # another map, one game
    python3 port/online/system_link_game_test.py --drive-d DIR --map NAME --map-seconds 90 --actions 3   # the varied actions, with a vehicle
    python3 port/online/system_link_game_test.py --drive-d DIR --map NAME --map-seconds 60 --actions 3 --no-sse-fixup   # stop 10 as it faults
    python3 port/online/system_link_game_test.py --drive-d DIR --map NAME --map-seconds 100 --actions 4   # the vehicle fire, three turns
    python3 port/online/system_link_game_test.py --drive-d DIR --map NAME --map-seconds 100 --actions 4 --one-game --kill-edge   # its first vehicle at a kill volume's edge (round 258)
    python3 port/online/system_link_game_test.py --drive-d DIR --map-seconds 62 --voice   # voice: the lobby, then three rounds of turns in the map
    python3 port/online/system_link_game_test.py --drive-d DIR --one-game --speak FILE   # the host speaks a sound file in the lobby
    python3 port/online/system_link_game_test.py --drive-d DIR --one-game --clients 2 --speak FILE --speakers   # the last client hears it on the speakers
    python3 port/online/system_link_game_test.py --drive-d DIR --one-game --clients 2 --speak FILE --speakers --host-sound   # the sound output and the headset on one stand-in library (round 255)
    python3 port/online/system_link_game_test.py --drive-d DIR --windows --one-game --clients 2 --speak FILE --speakers --host-sound   # the same as Windows programs: the wave calls
    python3 port/online/system_link_game_test.py --drive-d DIR --windows --one-game --clients 2 --speak FILE --speakers --host-sound system   # Wine's own wave calls, on a null device
    HALO2_PORT_XBE=FILE python3 port/online/system_link_game_test.py --drive-d DIR --one-game   # the game source as it is: the physics start-up values from FILE (round 252)
    python3 port/online/system_link_game_test.py --drive-d DIR --lag 50,20,10   # over a worse link
    python3 port/online/system_link_game_test.py --drive-d DIR --one-game --clients 2 --vanish host   # the host goes without a word
    python3 port/online/system_link_game_test.py --drive-d DIR --one-game --clients 2 --late   # the last client joins the game under way
    python3 port/online/system_link_game_test.py --drive-d DIR --windows   # every copy a Windows program, under Wine
    python3 port/online/system_link_game_test.py --drive-d DIR --mixed host   # a Windows host with POSIX clients (client: the other way)

    python3 port/online/changing_network_test.py          # cards, cables, floods: 13 parts, 20 s (no game needed)
    python3 port/online/changing_network_test.py --only cable,moved --online DIR   # some of them, on another checkout's files
    python3 port/online/headset_server_test.py            # the sound server goes and comes back, 6 s
    python3 port/online/stranger_test.py --reuse          # a stranger against real copies, 35 s
    python3 port/online/network_away_test.py --drive-d DIR --reuse   # a game that loses its network for 1 s, four times
    python3 port/online/network_away_test.py --drive-d DIR --reuse --map-seconds 3600 --every 180   # the same for an hour
    python3 port/online/network_away_test.py --drive-d DIR --reuse --away 8 --every 16 --map-seconds 85 --expect still-in   # 8 s: the players' places differ, nobody is out
    python3 port/online/network_away_test.py --drive-d DIR --reuse --away 40 --every 10 --map-seconds 65 --expect thrown-out   # too long: they lose each other

    python3 port/online/menu_run.py --tag T --drive-d DIR --copy host=system-link-host \
        --copy client=system-link-join                        # two copies from the title into a system link lobby
    python3 port/online/menu_run.py --tag T --drive-d DIR --copy live=xbox-live   # the main menu's Xbox Live item
    python3 port/online/menu_run.py --tag T --drive-d DIR --copy live=xbox-live-sign-in --taps \
        --env PORT_ONLINE_ACCOUNTS=PortPlayer                 # sign in with one of the port's accounts (round 247)
    python3 port/online/menu_run.py --tag T --drive-d DIR --copy live=xbox-live-sign-in-cancel --taps \
        --env PORT_ONLINE_ACCOUNTS=PortPlayer                 # the same, and the failure dialog's cancel (round 248)
    python3 port/online/menu_run.py --tag T --drive-d DIR --copy host=system-link-host \
        --copy client=system-link-join --taps --join-failures 1 \
        --end-after-join 20                                   # one join, measured: frame times in summary.txt (round 248)
    python3 port/online/menu_run.py --tag T --link --link-arg=--port-opt --link-arg=3 ...   # link first
    python3 port/online/menu_run.py --tag T --drive-d DIR --name seed --copy host=system-link-host \
        --keep --until-cached 0,1,2,3 --seconds 5400       # fill one copy's map cache, keep its drives
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host \
        --root-files 'z/cache00[01].map' --root-files 'n/cache00[23].map' --root-files z/preferences.dat \
        --copy host=system-link-host-start \
        --copy client=system-link-join --taps --last-stay 900   # the game from the menus
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host \
        --copy host=system-link-host-start --copy client=system-link-join \
        --taps --last-stay 900                                 # the same from the seed's whole drives: each copy takes its saved profile (round 264)
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host --profile kept \
        --copy host=system-link-host --taps                    # a saved profile or none: the plan stops where the drive has none
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host --profile-name host=NAME \
        --profile-name client=OTHER --copy host=system-link-host-start \
        --copy client=system-link-join --taps                 # each copy a saved profile by its name (round 265)
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host --profile new \
        --copy one=main-menu --taps --keep                    # one more profile beside the saved ones, then the main menu
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host --profile-name NAME \
        --copy one=title-profile --env HALO2_PORT_AUTO_LOGON=1 \
        --env PORT_ONLINE_ACCOUNTS=ACCOUNT --taps             # a profile that remembers ACCOUNT signs in at once (round 265)
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host --profile-name host=NAME \
        --profile-name client=OTHER --copy host=system-link-host-start --copy client=system-link-join \
        --env HALO2_PORT_AUTO_LOGON=1 --env PORT_ONLINE_ACCOUNTS=ACCOUNT \
        --env HALO2_PORT_XBE=EXECUTABLE                       # NAME remembers ACCOUNT: Cancel, NAME again, "Don't sign in", the game (round 266)
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host --profile-name host=NAME \
        --profile-name client=OTHER --copy host=system-link-host-game-end \
        --copy client=system-link-join-game-end --env HALO2_PORT_XBE=EXECUTABLE \
        --game-seconds 45                                     # a game to its end: the pause screen's end game, the results, the lobby again (round 267)
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host \
        --copy host=system-link-host-game-end --copy client=system-link-join-game-end \
        --copy client2=system-link-join-game-end --copy client3=system-link-join-game-end \
        --windows-copy host --windows-copy client2 --env HALO2_PORT_XBE=EXECUTABLE \
        --games 2 --review --pause-look                       # four copies of both kinds, two games, the lobby's review of the results
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host \
        --copy host=system-link-host-game-end --copy client=system-link-join-game-end \
        --copy client2=system-link-join-game-end --env HALO2_PORT_XBE=EXECUTABLE \
        --games 2 --leave client2                             # client2 leaves from the first game's results; the second game has two members
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host \
        --copy host=system-link-host-game-end --copy client=system-link-join-game-end \
        --copy client2=system-link-join-game-end --env HALO2_PORT_XBE=EXECUTABLE \
        --quit host                                           # the host quits the running game; the copy that leads then ends it, and both go back to the lobby
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host \
        --copy host=system-link-host-game-end --copy client=system-link-join-game-end \
        --copy client2=system-link-join-game-end --env HALO2_PORT_XBE=EXECUTABLE \
        --quit host --games 2                                 # and the copy that leads starts and ends a second game from that lobby (round 268)
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host \
        --copy host=system-link-host-game-end --copy client=system-link-join-game-end \
        --copy client2=system-link-join-game-end --env HALO2_PORT_XBE=EXECUTABLE \
        --fight --seconds 3600                                # the players fight until one has the score to win (round 268)
    python3 port/online/menu_run.py --tag T --drive-d DIR --root-from seed/host \
        --copy host=system-link-host-game-end --copy client=system-link-join-game-end \
        --copy client2=system-link-join-game-end --windows-copy client --env HALO2_PORT_XBE=EXECUTABLE \
        --fight --fight-copy client --seconds 3600            # only client's player fires: a joining Windows copy wins
    python3 port/online/menu_run.py --tag T --drive-d DIR --windows --copy host=system-link-host \
        --copy client=system-link-join --taps                 # the copies as Windows programs, under Wine (round 263)
    python3 port/online/menu_run.py --tag T --drive-d DIR --windows --windows-library ucrtbase \
        --copy live=xbox-live-sign-in --taps --env PORT_ONLINE_ACCOUNTS=PortPlayer   # with the other C library

`menu_run.py` needs a run image with the native networking (`port/link.py
--compiler clang --online-native`, or `--link`); with `--port-opt 3` the
software pixel stage draws a menu frame in about a second with three
copies running. Each copy's folder (`build/port/T/menu-run/NAME/COPY/`)
keeps `stderr.txt` (every line with its time), `plan.txt` (the screens
and presses), `pad.txt` (the presses asked for) and `frames/` (a PNG
picture every 5 s when the frame changed); its drives are deleted after
the run (`--keep` keeps them). `summary.txt` beside them has each copy's
screens, presses, online service calls and stop, and (round 248) its
frame times: the runner reads `menu_pad.c`'s count of the game's reads of
the gamepad, one a frame, once a second, and gives the seconds a frame
over the run, each minute, and from each join's A to its end, for the
joining copy and the others. `--end-after-join S` ends the run S seconds
after a copy's join step has ended (joined, or stopped in it). Rounds 245
to 249 had `--stand-in-stream-types`, a measurement that put the port's
`g_528000.collection` in place of retail's address (0x528588) in
`network_stream_allocate`'s code; the game source stores the object's
address since batch 666, and the option went in round 250.

Since round 246:
- The runner logs each copy's map cache to `cache.txt` and to the
  summary: the map each slot's file holds once its copy has finished.
  A copy writes the slot's header last, so a header that names a map
  is a finished copy.
- `--until-cached 0,1,2,3` ends the run once every copy holds those
  slots.
- `--root-from RUN/COPY` starts every copy with one copy's kept drives.
  With `--root-files GLOB` only the matching files are copied. A system
  link game needs the four slots `z/cache00[01].map` and
  `n/cache00[23].map`, and the global preferences `z/preferences.dat`:
  at start-up `function_2136c0` (0x2136c0) deletes every cache slot when
  the preferences' language or build number (0x2651) differs from the
  game's. Without the file, the defaults differ, and the copies start
  again from nothing (round 246, run g1). The profile (`u/`) is left out,
  so every copy still makes a profile of its own from the title. The
  slot files are made at their full size, mostly holes, so the empty
  slots are not worth copying. Since round 264 the plans also start from
  a copy's whole drives (no `--root-files`): the title's list then has
  the saved profile in focus, and the plans take it ("Runs from kept
  drives").
- `--taps` makes every press a tap. At two to five seconds a frame a 2 s
  hold can fall between two reads of the gamepad and be lost; a tap
  stays down until a read has seen it.
- `--last-stay SECONDS` sets the plans' last wait.
- A join that fails is made again. When the main menu comes back with a
  message, the runner answers it with A, makes the main menu's choice
  again, and joins again, at most five times. (In run g4 the client gave
  up the host's key 13 s after it registered it; the message's box drew
  with no text. Round 247 found why: "Why a join fails (round 247)".)
- `--watch NAME+OFF->OFF2:SIZE` follows one pointer. For example,
  `g_4e0350->0x10:4` gives the scenario's type: 2 for the main menu, 1
  for a multiplayer map.
- A TERM or INT signal to the runner ends the run the way the time limit
  does.
- `--join-failures N` (round 247): how many failed joins a plan makes
  again before it stops (5 by default). With 1 the first failed join
  stops the plan, so the failure shows.
- The plan `xbox-live-sign-in` (round 247) takes the main menu's Xbox
  Live item, moves onto the first account in the list and presses A.
  It needs `--env PORT_ONLINE_ACCOUNTS=NAME`. Round 248's plans go on from
  there: `xbox-live-sign-in-cancel` presses A on the failure dialog's
  Cancel (where the focus starts), `xbox-live-sign-in-troubleshooter`
  moves up and presses A on Start Troubleshooter, and
  `xbox-live-sign-in-continue` presses A on the profile screen a
  connected sign-in leads to (only reached with scratch answers:
  "Sign-in past the presence cache").
- `--profile any|kept|new` (round 264): what a plan takes from the
  title's list of profiles. `any` (the default) takes the item in focus.
  `kept` takes a saved profile, also when the focus starts on "create
  new profile" (B on the name screen, START, one move down, A), and
  stops the plan when the drive has none. `new` stops the plan when a
  saved profile was taken (seed the drives without `u/` for a new one).
  The summary's `profile:` line says which a copy took and how many
  saved profiles its drives had at the start.
- A plan that stops before its end says so in the summary: "plan:
  stopped at step N of M" (round 264; it read "M of M steps done").
- The copies get no display variables, so no window opens.

The three whole-game scripts take `--windows` (and `--windows-library
ucrtbase`), and pass `--link-arg ARG` on to `port/link.py`. With
`--reuse` a Windows run needs the tag's Windows image from an earlier
`--windows` build. `menu_run.py` takes the two options as well (round
263): its copies are then the tag's Windows image under Wine, which
`port/link.py --windows` builds beside the run image (`--link` adds
`--windows` to its link). The runner signals no Windows copy: each ends
itself ("The host threads' stacks, and the menu runs as Windows
programs").

The system link test runs every copy on 127.0.0.1 with a base of its own
and the partner's base in `PORT_ONLINE_LINK_BASES`, so its broadcasts go
to 127.255.255.255 and nothing leaves the machine. Its join mode stands
in for one piece of the port build that a join needs and discovery does
not: the network's memory stage (`function_81780`, the first entry of the
stage table). A stand-in goes when its cause is fixed: one for five
globals retail keeps inside the network configuration went when the game
source made them the configuration's fields; one for eight slots for a
connection's own client went in round 231 with `c_entry_table`'s slots on
main; and one for the message types address that `network_stream_allocate`
stored as retail's (0x528588) went in round 250, after batch 666 gave the
game source the object's address. Join mode now checks that address in
each stream instead (one check). Output goes to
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
a game file and `online_host.c`, `online_host_windows.c`, `voice_sound.c`,
`voice_sound_windows.c` and `voice_codec.c` as host code (they need the
host's threads, mathematics and run-time loading libraries), and
`menu_pad.c` as host code too (it needs the runtime's gamepad calls), and
link them all: each host's part is empty on the other host. Leave the test files out (`*_test.*`,
`*_test_host.c`, `*_test_server.c`). `port/link.py` does all of this: it
collects this folder, and its `--online-native` turns the native families
on.
