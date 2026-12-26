# From the mixer to the sound card

`output.c` gives the mixer's frames to one sink: the wave file, a host output, or
nothing. The host outputs are `pulse.c`, `alsa.c` and `output_windows.c`. Each
loads the system's library when it is asked for, so the program needs none of them
to start. `auto` tries the server, then the card, and says in one line which it
took.

**The queue.** The mixer never waits for the sound card. `host_output.c` keeps a
queue between the two: the mixer copies its frames in, and one thread hands them
to the system in whole pieces of 10 ms, as the Windows output keeps ten of them,
however short they are. The first frames wait until half the queue is full, 100 ms, so
the mixer or the card can be held up that long and nothing is lost. When the card runs
dry the queue fills to half again before it goes on. When the queue is full the oldest
frames give way. The system's library is asked to hold the whole 100 ms: what waits in
the queue is no help while the thread that hands it on is held up. A sound is heard no
later for it: through a real sound server, 119 to 131 ms after it was mixed, with 50 ms
at the server as with 100. At the end of a run one line gives the dry spells and the
frames that gave way, if any (`sound: NAME output: N underruns, M frames dropped`).

**How far behind.** `sound_output_behind` counts the frames in the queue and
those the device says it has yet to play. On Windows the playback position can
show a delay even after the driver has returned the blocks. A film's pictures
follow [that count](../../library/docs/movies.md). A headset may add a delay the
driver cannot report. Through PipeWire, the sound server of most Linux desktops, it is
off by up to 40 ms in the first 20 s, then by 10. Other pictures keep their own pace.

**The card's own clock** (`clock_follow.c`) runs a little fast or slow beside the
PC's. The queue's level shows by how much, and the thread leaves out or repeats
single frames, two in 10 ms at most, spread evenly. A card 3,000 parts in a million
off, far more than real ones are, plays an hour without a gap. A change to a device
with a longer delay is not taken for a slow clock.

**A host that fails.** All calls into the system's sound library are made on the
queue's thread, so none can hold the game up for long:

- The start waits five seconds at most; a host that answers later is heard then.
- With no sound card, with one that another program has to itself, or after a write
  that fails (a headset pulled out, a server started again), the queue looks for one
  every second. The mixer goes on, so the sound comes back where the game is by then.
- Only a library that is missing, or lacks the calls, ends it for the run
  (`unavailable, using silence`).
- The end waits for the queued sound and three seconds more. A thread that is
  still in the library then is left behind.

The thread stays when an output closes: a program that ends as one of its threads
does can fault. On Windows the library stays loaded too, by the runtime's one loader
(`port/runtime/host_wave.h`). The Linux libraries go with their device, so a card
plugged in later is seen. The Android output (`android/aaudio.c`) waits up to two
seconds for room in a write, since a wireless headset can take long until it plays,
and counts the way to the headset into its delay.

**The wave file** is written as the mixer goes, its header kept true, so a run that
is stopped leaves a file that plays. A device made again in the same run goes on
with it. It ends at the format's 4 GB.

## The device's clock

One counter of output frames follows the PC's steady clock. A call that changes a
sound first renders everything due before it. The console's hardware played on
between the game's calls. Here, while a host output plays, a thread takes the
device's lock every 10 ms and renders what is due, so a long frame of the game's
leaves no gap. The game is told that a sound is over on its own thread, at its
next work call, as it expects. With a wave file or no output there is no such
thread, and the game's calls do it all.

A PC that slept, or a program that was stopped, comes back to a clock that is far
ahead. More than two seconds between two looks are left out, and every sound goes
on where it was. Without the thread one call renders a minute at most.

The device opens its output when the game makes it, and lets the queue play out
when the game gives it back or the program ends. Both threads start with the first
device and stay. Each has a signal stack of its own, for a stack overflow's report.

On Windows both go before the program's other threads (`urgent.h`): there, threads of
one priority take turns on a busy processor, for some tens of milliseconds each, and
could so hold the sound up for longer than the card has. Linux lets no player's
program raise a thread. On a PC whose processors all draw, the one that feeds the card
can be held up for 50 to 150 ms: that is why the card is given the whole 100 ms.

**While the graphics driver holds the game up.** The game hands on its music, its
speech and its longer effects piece by piece, once a picture, and is two pieces ahead
at most: 0.74 s for the music. On the console no picture is late by more than a
moment. Here the driver can hold a draw for seconds while it makes a shader for the
first time. For waits of its own, such as a map being read, the game has a routine that
keeps its sounds going (`sound_system_update_while_waiting`). So the graphics folder
says when the game's thread goes into the driver and when it is back (`waits.h`). From
the 60th millisecond on, the clock's thread calls the game's routine in its place. The
two never run at once: the game's thread goes on only when no such call is under way.
In a cutscene the sounds stop with the picture instead, so that the words stay with the
lips.

The graphics folder makes the two calls round every wait for the driver
(`port_stop_begin`, `port_stop_end`). Without them the menus' music stopped for up to
23 s on a slow PC that made its shaders for the first time; with them no sound waits
for more than 0.15 s. What stays silent is a stop before the game has begun its first
sounds.

## Six speakers

With `CHANNELS` unset the output asks the system how many speakers its default
device has: the server for its channel map, the kernel's library for the card's
channels and their map, Windows for the format it mixes in. Six are the front
pair, the centre, the low frequency and a rear or side pair; everything else gets
the pair. The device answers the game's question about the speakers by that, as the
console did by its own setting, and the game then sends its sounds as it does for
that many. A change of the speakers counts from the next start on. A card without
a server that could play six says so even when only two are plugged in;
`CHANNELS=2` helps there. One that takes more than six and no fewer gets the pair.
A device that then refuses six, as headphones in the speakers' place, gets them mixed
to two: the centre and the rear at 0.7071 and the low frequency at 1/2 on the front
pair's sides. One line says so. A sound server does that by itself.

The order in a frame is front left, front right, centre, low frequency, rear left,
rear right; an output puts it into the system's order. The low frequency channel
gets the whole band, and a receiver keeps what it plays of it.

## What the game may rely on

- The device is counted: a second maker gets the same one, and the last release
  gives everything back.
- A buffer without samples of its own is an input for streams. Stopping a buffer
  keeps its place, pausing freezes it, and a place past the end is the end.
- A stream takes two packets from the game. A packet's state is `0x8000000a` until it
  is over; then the count of bytes and 0 are written, at the frame it ended. The game
  is told at its work call and can hand on the next packet there, which goes on
  without a gap. A stream that has run dry is silent and starts afresh.
- A flush gives the packets back before it returns, with the bytes that were played
  and a failure's status. A timed one lets the envelope fall first.
- Places and rooms wait for the game's commit and take effect together.
- The campaign's pause screen lets every sound of the level fall within 0.25 s, as
  the game asks, and nothing is heard until the player goes on. Then the game hands
  each stream its packet again, from the place it has counted itself, with a rise of
  0.1 s. `sound_format_duration_to_bytes` reads its tables by the wrong one of its two
  numbers, so in the port `sound_voice_restart_stream` hands them over the other way
  round: otherwise a voice would go on up to 1.6 s too far and in the middle of a block,
  which is a loud noise.
- The game asks for the speakers once, when it starts. It has no screen for them, so
  the PC's own setting decides, and a change counts from the next start.

**Calls that no level reaches.** The game's code can also make these, but nothing in
its 30 maps leads there, so only the tests hold them: a buffer's samples locked and
its place set (for a sound effect with a curve; the maps carry one and none uses it),
and a buffer asked for its state, stopped, or given new levels for its bins (for a
sound that keeps a voice to itself; the game never asks for one). Buffers and the
device are given back only by the game's own shutdown.
