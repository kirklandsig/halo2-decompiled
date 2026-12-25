# The sound device

The game hands the console's sound hardware its voices, streams and rooms, and
the hardware plays them. In the port this folder is that hardware: it takes the
same calls, mixes the voices itself into 48,000 frames a second of 16 bits, for
two or six speakers, and brings them to the PC's sound card. The game's own sound
code is unchanged and decides what plays, how loud and where.

First what is in the folder and how to test it, then how each part works:

- [Files](#files)
- [Build and test](#build-and-test)
- [Settings](#settings)
- [What the port knows and what it chose](#what-the-port-knows-and-what-it-chose)
- [From the mixer to the sound card](#from-the-mixer-to-the-sound-card)
- [The device's clock](#the-devices-clock)
- [Six speakers](#six-speakers)
- [Samples and pitch](#samples-and-pitch)
- [Levels and the way to the speakers](#levels-and-the-way-to-the-speakers)
- [Placed sounds](#placed-sounds)
- [Filters, oscillators and envelopes](#filters-oscillators-and-envelopes)
- [Rooms](#rooms)
- [The game's music](#the-games-music)
- [Voices of other players](#voices-of-other-players)
- [What the game may rely on](#what-the-game-may-rely-on)
- [Not done](#not-done)

## Files

A sound's way through the folder: the game's call (`buffer.c`, `stream.c`), its
samples and their processing, the way to the speakers and the rooms, the mix, the
queue, the sound card.

| Subject | Files |
| --- | --- |
| The device, its lock and its records | `device.c`, `common.c`, `state.h` |
| The game's calls on buffers, streams, the music's decoder object and the rooms | `buffer.c`, `stream.c`, `decoder.c`, `effects.c` |
| One sound: its samples, oscillators and envelope, filters, walls | `samples.c`, `bytes.h`, `modulation.c`, `filter.c`, `environment.c` |
| Its way to the speakers, the inputs that sounds play into, the rooms' echo | `routing.c`, `bus.c`, `routing.h`, `reverb.c` |
| The clock, and the mix to 16 bits | `mixer.c` |
| Which output, and the wave file | `output.c`, `output.h`, `wave_file.c`, `wave_file.h` |
| The queue to the sound card, and the card's own clock | `host_output.c`, `host_output.h`, `clock_follow.c`, `clock_follow.h`, `urgent.h` |
| The systems' sound: Linux; Windows; a phone; the Mac's is in `port/macos/sound` | `pulse.c`, `alsa.c`, `output_linux.h`; `output_windows.c`, `com_windows.h`; `android/aaudio.c` |
| The music | `music.c`, `music.h`, `music_linux.c`, `music_windows.c` |
| The other players' voices | `voice_source.c`, `voice_source.h` |
| The sounds kept going while the graphics driver holds the game up | `waits.c`, `waits.h`, `waits_game.cpp` |

The device is C, built with the flags in `test_build.py`, which `port/link.py` reads
too when it links the whole game. It takes every `.c` file here but the tests'.

## Build and test

    python3 -P port/sound/test.py

It needs clang for both 32-bit targets, LLVM's symbol reader, GNU objcopy and the
32-bit C library. The Windows part also needs Wine and the Windows build's tools
(`port/link/README.md`); without them it is left out, and a line says so. No sound
card is needed: every output plays into a stand-in of the system's library, which
keeps a card's pace, runs fast or slow, stalls, fails and goes away as it is told.
The whole test takes two to thirteen minutes, by the load of the machine. Its log,
its summary and its wave files are in `build/port/sound/`.

`--only WORD...` runs the parts with one of the words in their name (`--only music`,
`--only Windows`), and `--baseline` only lists the game's calls.

`test.py` holds the calls against the game's and runs the parts. Each part is a
function in a module of its subject, which starts the C program named beside it and
judges what that wrote:

| Part | What it holds the device to | Files |
| --- | --- | --- |
| startup to effects, game | each call by itself, and the game's own sound driver on the device | the `*_test.cpp` files, in the game's own build |
| mixer, processing | every sample against a second working in Python | `test_reference.py`, `mixer_test.cpp`, `processing_test.cpp` |
| host outputs | every frame arrives once, in order, without a gap: slow, fast, lost and late hosts, changes of devices, the delay the queue tells | `test_outputs.py`, `test_queue.py`, `test_lost_hosts.py`, `outputs_test.c`; `follow_test.c`, hours of playing on a clock of its own |
| device clock, clock edges, device order | the sound goes on while the game does not call; a PC that slept; three devices in one program | `test_clock.py`, `clock_test.c`, `order_test.c` |
| six speakers, host speakers | each speaker's own sound, in each system's order; what the system says it has | `test_speakers.py`, `surround_test.c` |
| positions, room sends, gliding gains | every sample of a sound that is placed, moved or cut off | `test_positions.py`, `positions_test.c` |
| gliding levels | the same for the levels the game sets itself | `test_levels.py`, `levels_test.c` |
| full scale, the rooms' echo, the game's numbers | the cut of a mix that is too loud; the echo's level, delays and decay, and no copy that stands out; each number over the range the game uses, against what it stands for | `test_numbers.py`, `loud_test.c`, `echo_test.c`, `numbers_test.c` |
| music | the container and the decoder | `test_music.py`, `music_test.c` |
| voices, sound threads, thread priorities, the game's waits | the talkers, and their queues when the voice comes late; a stack overflow on each thread, and its priority on Windows; when the clock's thread steps in for the game | `test_threads.py`, `voice_source_test.c`, `threads_test.c`, `waits_test.c` |

What the parts share: `test_build.py` (the compilers' commands and the game's
callers), `test_bench.py` (the bench that links and starts a program),
`test_windows.py` (the same bench for Windows programs under Wine), `test_runs.py`
(what a run wrote, and the pauses a busy machine puts into it), `checks.h` and
`observe_test.c` (the C programs' checks, the test's own clock, and a look into the
device). The stand-ins are `outputs_test_alsa.c`, `outputs_test_pulse.c`
and `outputs_test_wave.c` for the sound outputs, whose settings are listed in
`outputs_test_host.h`, and `music_test_linux.c` and `music_test_windows.c` for the
music's decoder.

## Settings

A player needs none of these. Every name begins with `HALO2_PORT_SOUND_`.

| Setting | What it does | Unset |
| --- | --- | --- |
| `OUTPUT` | `auto`: the first way to the speakers that is there. By name: `pulse`, the Linux sound server; `alsa`, a Linux sound card without one; `windows`; `coreaudio` on a Mac; `aaudio` on a phone. `off`: silence | nothing is heard, but on a phone, where it is `auto`. The Windows program's own start, `play.sh` and the folders made by `port/window/demo.py` choose `auto` |
| `CHANNELS` | `2`: the front pair; `6`: six speakers; `auto`: as many as the PC says it has when the game starts | `auto`; the pair for a wave file |
| `ALSA_DEVICE` | the sound card's name for `alsa` | the system's default |
| `QUEUE_MS` | how much sound may wait for the card, 40 to 10,000 ms; the sound is heard half of it later | 200 |
| `FOLLOW` | `0`: the card's own clock is not followed, for a measurement | followed |
| `TICK_MS` | how often the mixer works, 1 to 1,000 ms; `0`: only at the game's calls, for a measurement | 10 |
| `WAV` | a file that gets the sound in the card's place | none |
| `MUSIC_LIBRARY`, `PULSE_LIBRARY`, `ALSA_LIBRARY`, `WINDOWS_LIBRARY`, `WINDOWS_SPEAKERS_LIBRARY`, `COREAUDIO_LIBRARY` | another file for the music's decoder or for the system's sound library, for the tests' stand-ins | the system's |

A value that cannot be used gets the default, or the nearest limit, and one line
says so. No setting changes what the game's sounds are: they name where the sound
goes and how it gets there.

## What the port knows and what it chose

There is no recording of a console here to compare with, and nobody has listened
to the rooms yet. What this folder can show is that it does what the game's own
numbers say, wherever the game's code gives a number its meaning. Where the game
leaves something to the hardware, the port follows what is public about the
hardware, and where nothing is public it chooses.

**From the game's numbers:** pitch, volume, every send's level, the low-pass, a
source's highs behind a wall, a room's level, delays, decay and highs, the
oscillator, the envelope, and the times at which the game is told that a sound is
over. The test compares each of them. The same was done for whole scenes: the sounds
that the game's own calls ask for in menus, the campaign, split screen and system
link came out within one step of 32,768 of the level those numbers give, wherever no
level was on its way to a new one, and every sound the game asked for was played to
its end, or cut short or left out by a rule of the game's own.

**From public descriptions of the console's hardware:**

- The console sums its voices in 32 bins of 24 bits, and a signal processor makes
  six channels of them ([the sound hardware](https://xboxdevwiki.net/APU)). That
  processor's family replaces a result that is too large by the largest number of
  its sign ([its manual](https://ecse.rpi.edu/courses/CStudio/dsp56303/56300fm.pdf),
  3.2.6.2). So the port **cuts a mix that is louder than 16 bits hold flat**, each
  speaker by itself, and turns nothing down. The game has a headroom setting of 0
  to 7 for each bin, which halves the bin at each step, and sets it to 0 for all.
  The cut is rare, one to four frames in 10,000, and is heard as a rasp where several
  explosions come together.
- Neither the description nor the game's code takes anything out of the lowest
  tones, so the port **keeps what lies under 10 Hz**. Two sounds of nature in the
  game's data have most of their level under 20 Hz.

It is not known what the console's analogue output did with the lowest tones, nor
whether it cut a bin before the bins were added up. The port cuts once, at the end.

**The port's own choices,** where neither the game nor a public description says
what the hardware did:

- how a placed sound is shared between the front and the rear speakers, that two
  speakers play the two shares at the root of their squares, and the 0.7071 at which
  they get the centre and a room's rear returns;
- that a level the game moves glides to its new value, and for how long;
- the shape of a room's echo: how many returns there are and where they fall (the
  game's numbers set its level, delays, decay and highs);
- the oscillators' wave, the straight rise and fall of the envelope, and the
  peaking filter;
- the straight line between two samples of a sound played at another rate;
- the 0.1 s from the mix to the speakers. The console's hardware had about 0.01 s in
  hand. The port's own side does with less: the whole game ran without a dry spell
  with `QUEUE_MS` at 40 on Linux and at 60 in the Windows program. The rest is kept
  for real sound cards, sound servers and wireless headsets.

## From the mixer to the sound card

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
follow that count (`port/library/README.md`). A headset may add a delay the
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

## Samples and pitch

- Whole samples are 8 bits unsigned or 16 bits signed, in one or two channels.
- The game's compressed form is blocks of 64 frames in 36 bytes a channel
  (`samples.c`): a first sample of 16 bits, a step index, and 63 steps of four
  bits, the low half first, the channels in turn by four bytes
  ([public description of the steps](https://www.cs.columbia.edu/~hgs/audio/dvi/IMA_ADPCM.pdf#page=31),
  section 6.2).
- A pitch counts from the mixer's 48,000 frames a second and not from the sound's
  own rate: `48000 * 2^(pitch / 4096)`. The game's writer starts from -501 for a
  sound of 44,100, -4597 for 22,050 and -2396 for 32,000
  ([its limits](../../src/sound_driver_channel_properties.cpp)). A sound the game gives no pitch
  plays at its own rate.
- Between two samples the mixer draws a straight line, also over the edge of a loop
  or of two packets.

## Levels and the way to the speakers

The game writes a level in hundredths of a decibel, `2000 * log10(gain)`
([conversion](../../src/sound_driver_voices_and_fades.cpp)). At -6400 and below it is silence, at
0 full level. A voice's own level, each send's and each bin's headroom multiply;
the sums are floating point and become 16 bits once, at the end.

| Bin | On two speakers |
| --- | --- |
| 0 or 6, 1 or 7: front left, front right | that side, 1 |
| 2: centre | 0.7071 to each side |
| 3: low frequency | 1/2 to each side |
| 4 or 8, 5 or 9: rear left, rear right | that side, 0.7071; for a sound that has a front bin too, see [Placed sounds](#placed-sounds) |
| 10: the rooms' send | nothing by itself |
| 14: the curves the game plays into itself | 1/2 to each side |
| 11 to 13, 15 to 30 | what the inputs assigned to that bin make of it |
| 31 | the voice a stream is given to, with that voice's level, place and room |

A sound of one channel goes to every bin in its list. One of two gives its left and
right in turn, in the list's order. An empty list is silence; no list is the front
pair.

**Gliding.** The game moves its levels and places once a frame. A step there would
be heard as a click, or as a rattle while something moves, so each path to a
speaker goes from the level it has to the new one in a straight line that lasts as
long as the voice's last move is old: at an even pace it arrives as the next move
comes. It takes a block of 256 frames at least and half a second at most. A voice
that has been at rest for more than three of the game's frames takes one of them,
so what a scene cuts off is silent at once. A sound that starts, or starts again,
has its own level from its first frame. Another player's voice does the same. Its
list in a map names four of five speakers and leaves the quietest out, so a speaker
goes and another comes as the listener turns; each keeps its place in the talker's
own list, silent while the game leaves it out, and falls and rises in a line too.

## Placed sounds

Only a voice made for it is placed ([the game's set-up](../../src/sound_driver_voices_and_fades.cpp)).
The game keeps each player's listener itself and gives every place as seen by the
player who hears the sound, so the device's listener never moves. The game also
works out how a sound falls off with distance, its cone and its Doppler shift, and
gives them as levels and pitches. It sets the device's own distance and Doppler
rules so that they do nothing.

With `p` the sound's direction along the listener's right and `q` along its front,
the left and right shares are `sqrt((1 - p) / 2)` and `sqrt((1 + p) / 2)`, the front
and rear shares `sqrt((1 + q) / 2)` and `sqrt((1 - q) / 2)`. The four products
squared add up to one, so a sound has the same power wherever it is.

**On two speakers** the front and the rear share of a side come out of one speaker.
Added up as they are they would be up to 1.21 times the sound's level, since both
carry the same samples. The port takes the root of their squares added up, which
leaves a side its left or right share: a placed sound is as loud on two speakers
wherever it stands, and never louder than the game's number. The same goes for a
sound of one channel that the game shares among the speakers itself, and for
another player's voice in a map; a side of it that has only a rear bin keeps that
bin's level. Two of the game's own rules agree with it: it counts a sound at four
speakers as the root of their squares ([its levels](../../src/sound_driver_channel_properties.cpp)),
and on two speakers its own sends move a sound from behind to the front as loud as
it is ([its sends](../../src/sound_stream_codecs.cpp)).

**The centre** is added as it is, at 0.7071 to each side. The game reckons with that:
it gives the same line of speech 10 dB less at the centre on two speakers than on
six. A player's voice in the lobby and over the team's radio has one list for all
speakers, the front pair and the centre at full level, so two speakers play it at
1.71 times its level.

## Filters, oscillators and envelopes

**The low-pass** is the loop of two integrators that the game's two numbers belong
to ([their writers](../../src/sound_filter_coefficients.cpp),
[public description](https://ccrma.stanford.edu/~jos/svf/)): `band += step * (x -
low - damping * band)`, then `low += step * band`. The step is `2 * sin(pi * corner /
rate)`, written as a logarithm of 4,096 steps an octave, and the damping is the
resonance's inverse. The game's highest corner, 8,000 Hz, is a step of 1, where
every sample comes out as it went in. The game sets it on every placed voice, so
most sounds pass untouched. The other form is a
[peaking filter](https://www.w3.org/TR/audio-eq-cookbook/), and a sound of one
channel can have both. A filter works after the resampling and before the sends.

**The oscillators** count 1,500 steps a second. One moves the pitch, by 32 times
its depth of the 4,096 steps an octave. The other moves the corner, an octave for a
depth of 16, and the level, a decibel for 16.

**The envelope** counts 93.75 steps a second, 512 frames each: a rise at the start,
and a fall after the game lets go of a sound.

[The game's writers](../../src/sound_driver_channels.cpp) give the clocks, the ranges and
the units.

## Rooms

The game programs two rooms, for the place the player is in and the one before it,
and fades between them ([its writer](../../src/sound_driver_channels.cpp)). A sound reaches
them through bin 10, a placed one whole, whichever way the listener looks. Each room
comes back through four returns, two in front and two behind, whose levels the game
sets.

**What stands between.** The game gives each placed voice how much of it is blocked
directly and through a wall. The highs are taken down by that much and the lows by
a part of it, with a low-pass whose level at 5,000 Hz is the one asked for. A direct
block leaves the room's answer whole.

**The echo** (`reverb.c`) is a network of eight delay lines whose ends are mixed and
fed back ([public description](https://www.dsprelated.com/freebooks/pasp/FDN_Reverberation.html)).
In front of them four short all-passes make one click a train of dozens, so a
footstep never comes back as a second footstep. The early reflections are four such
trains for each speaker. The late field starts one reverb delay after them at the
level the game sets, whatever the decay time, and falls by 60 dB in the decay time,
at the reference frequency in the game's part of it. The four returns have different
echoes. A room at -64 dB or less is emptied at once, and both are when the game
loads its effects again.

The console ran a program of the game's file for this. The port keeps that file's
state, which the game reads and writes, but does not run the program: the echo is
the port's own.

## The game's music

The menus and some levels use WMA v2 (format tag `0x161`).
`music.c` reads the ASF container and hands blocks to the decoder.

- Android uses the [app's optional libavcodec](../android/README.md#music-and-films)
  through `music_linux.c`. The films use the same library.
- Linux: the 32-bit libavcodec, versions 58 to 63 (`music_linux.c`).
- Windows: `wmadmod.dll`, which every Windows since Vista has but the N editions
  (`music_windows.c`). There it comes with the Media Feature Pack (Settings,
  Optional features).

Without a decoder, the port reports it and each piece lasts its own length in
silence. The Linux packages, by the distributions' lists of December 2026:

| System | Package |
| --- | --- |
| Ubuntu 22.04; 24.04 and Mint 22; 26.04 | `libavcodec58:i386`; `libavcodec60:i386`; `libavcodec62:i386` |
| Debian 11; 12; 13 | `libavcodec58:i386`; `libavcodec59:i386`; `libavcodec61:i386` |
| Fedora 44, 45 | `libavcodec-free.i686`, or `libavcodec-freeworld.i686` from RPM Fusion when the log then says it cannot play the music |
| openSUSE Tumbleweed; Leap 15.6 | `libavcodec62-32bit`; `libavcodec58_134-32bit` |
| Arch | `lib32-ffmpeg` from the AUR |

On Ubuntu, Mint and Debian allow the 32-bit packages once first: `sudo dpkg
--add-architecture i386`, then `sudo apt update`.

**Where there is none.** The list of system link games and the lobby have no music: the game ends its
menu music there (`main_menu_music_check_screen`), at the soonest six seconds after it began.

**When the music stops for a moment.** The game feeds its music piece by piece, two
pieces of 64 KiB at a time, 0.37 s each, and hands on the next one when the device
says that one is over. So the game must come by within 0.74 s. That is the
console's own reserve: the port neither adds to it nor takes from it. It outlasts a
level's loading. So a gap in the music means that the program was held up for longer: by
other programs, or by pictures the processor has to draw beside them.

## Voices of other players

`voice_source.c` is one more source of the mix, for the players' voices that the
game sends to the speakers. The voice engine in `port/online` feeds it:

| Call | What it does |
| --- | --- |
| `sound_voice_route(talker, bins)` | the talker's bins, as the game gave them; none: the front pair |
| `sound_voice_enable(talker, on)` | plays the talker, or drops what it holds |
| `sound_voice_feed(talker, samples, count)` | more of its voice: 8,000 samples a second, one channel |
| `sound_voice_held(talker)` | how many samples have not been played |
| `sound_voice_left(talker)` | in how many milliseconds the talk runs dry; 0 when it just did in the middle of a word, -1 with no talk there. An engine that holds later pieces back for a missing one should give that one up when this gets low |

Talkers 0 to 15 are the game's, 16 to 19 its voice mail. Each is mixed like any voice
of the game's.

**Keeping a talk whole.** The game sends speech 12 times a second, several pieces of
20 ms at a time, and it comes later than that when the network or one of the two
programs was held up. So each talker has a queue:

- A talk starts with 120 ms in hand, or when its first sample has waited that long.
  The first send of a talk holds only 60 ms, and the next comes 83 ms after it.
- When the queue runs dry in the middle of a word, the word fades over 10 ms. It goes
  on as soon as 60 ms are there, and comes up over 5 ms. The next talk (what comes
  more than half a second later) waits 20 ms longer, up to 400 ms. After each talk
  without a break, and each six seconds of one, the wait is 20 ms shorter again.
- Sound that came late would stay late for as long as the talker makes no long pause.
  So the least that was in hand in six seconds is looked at. What that is over 80 ms
  (one send of the game's, so that a lost one is covered), and over what the breaks
  have added to the wait, was not needed: as much is left out of the pauses that
  follow, 20 ms at a time. Past 600 ms every fifth piece goes, whatever it holds.
- A queue holds a second at most; then the oldest samples give way.

Voice mail comes from this PC, so nothing of it is ever left out.

The numbers were tried on talks of 57 s with hardly a pause, sent as the game sends
them over made-up networks:

| Network | Breaks inside words | Sound that waits, on average |
| --- | --- | --- |
| each send up to 5, 30 or 60 ms late | none, none, 0.2 in a talk | 0.09 s |
| up to 100 ms late | 1.5 | 0.12 s |
| up to 200 ms late | 3.3 | 0.15 s |
| good, but nothing comes for 0.7 s once | that one | 0.18 s |

**Where the line is.** `port/online` has everything from the microphone to these
five calls: the headset, the voice mask, the packing for the network, the order in
which the pieces come, and who may be heard. This folder has everything from the
calls on: the queue, the way to the speakers by the bins, and the mix. So a
voice that is wrong before the calls is `port/online`'s, one that is wrong after
them is this folder's.

From one player's microphone to the other's mix a voice takes about 0.15 s, on one PC.
On the team's radio the game gives the voice the front pair and the centre at full
level, near and far, for 10 s at most.

The engine holds the pieces after a lost one back for 0.2 s, but gives the lost one up
when `sound_voice_left` says that the talk is about to run dry. That takes most of the
silence out of a talk with losses: 0.05 to 0.1 s in place of 0.2 to 0.35 s in each
minute, with 1 to 5 pieces in 100 lost.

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

## Not done

- Nobody has compared the port with a console, by ear or by a recording. A recording
  of the opening scene from a console would settle the cut at full scale, the lowest
  tones, the rooms, the rear speakers and what two speakers get of them.
- The console's own effects program is not run (see [Rooms](#rooms)).
- The outputs were tried with a real sound server (PipeWire 1.0) and made-up speakers,
  six too, whose devices came and went; the Windows output there through Wine. None was
  tried at a real sound card, a wireless headset or a Windows PC.
