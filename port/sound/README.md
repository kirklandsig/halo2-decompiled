# The sound device

The game hands the console's sound hardware its voices, streams and rooms, and
the hardware plays them. In the port this folder is that hardware: it takes the
same calls, mixes the voices itself into 48,000 frames a second of 16 bits, for
two or six speakers, and brings them to the PC's sound card. The game's own sound
code is unchanged and decides what plays, how loud and where.

- [Settings](#settings)
- [What is measured and what is a choice](#what-is-measured-and-what-is-a-choice)
- [What a player hears](#what-a-player-hears)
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
- [Files](#files)
- [Build and test](#build-and-test)
- [Not done](#not-done)

## Settings

A player needs none of these. Every name begins with `HALO2_PORT_SOUND_`.

| Setting | What it does | Unset |
| --- | --- | --- |
| `OUTPUT` | `pulse`: the Linux sound server; `alsa`: a Linux sound card without one; `windows`; `auto`: the first of these that is there | nothing is heard. `play.sh` sets `auto`; a folder made by `port/window/demo.py` has the sound when it is made with `--sound` |
| `CHANNELS` | `2`: the front pair; `6`: six speakers | as many as the PC says it has when the game starts |
| `ALSA_DEVICE` | the sound card's name for `alsa` | the system's default |
| `QUEUE_MS` | how much sound may wait for the card, 40 to 10,000 ms; the sound is heard half of it later | 200 |
| `FOLLOW` | `0`: the card's own clock is not followed, for a measurement | followed |
| `TICK_MS` | how often the mixer works, 1 to 1,000 ms; `0`: only at the game's calls, for a measurement | 10 |
| `WAV` | a file that gets the sound in the card's place | none |
| `MUSIC_LIBRARY`, `PULSE_LIBRARY`, `ALSA_LIBRARY`, `WINDOWS_LIBRARY`, `WINDOWS_SPEAKERS_LIBRARY` | another file for the music's decoder or for the system's sound library, for the tests' stand-ins | the system's |

A value that cannot be used gets the default, or the nearest limit, and one line
says so. No setting changes what the game's sounds are: they name where the sound
goes and how it gets there.

## What is measured and what is a choice

There is no recording of a console here to compare with, and nobody has listened
to the rooms yet. What this folder can show is that it does what the game's own
numbers say, wherever the game's code gives a number its meaning. Where the game
leaves something to the hardware, the port follows what is public about the
hardware, and where nothing is public it chooses.

**Measured against the game's numbers:** pitch, volume, every send's level, the
low-pass, a source's highs behind a wall, a room's level, delays, decay and highs,
the oscillator, the envelope, and the times at which the game is told that a sound
is over (`test.py`, "the game's numbers"), and whole scenes of the game
([What a player hears](#what-a-player-hears)).

**Taken from public descriptions of the console's hardware:**

- The console sums its voices in 32 bins of 24 bits, and a signal processor makes
  six channels of them ([the sound hardware](https://xboxdevwiki.net/APU)). That
  processor's family replaces a result that is too large by the largest number of
  its sign ([its manual](https://ecse.rpi.edu/courses/CStudio/dsp56303/56300fm.pdf),
  3.2.6.2). So the port **cuts a mix that is louder than 16 bits hold flat**, each
  speaker by itself, and turns nothing down. The game has a headroom setting of 0
  to 7 for each bin, which halves the bin at each step, and sets it to 0 for all.
- Neither the description nor the game's code takes anything out of the lowest
  tones, so the port **keeps what lies under 10 Hz**. Two sounds of nature in the
  game's data swing there: 83 and 90% of their level lies under 20 Hz.

Both were read, not heard. The cut is heard as a rasp where many loud sounds come
together:

| Two speakers | Frames cut | The most | What adds up there |
| --- | --- | --- | --- |
| The campaign from its start, 45 minutes | 0.011% | 1.88 times full scale | explosions: up to five of one kind within 0.13 s, each at the level the game gives it |
| Four games of two on a split screen, 30 minutes | 0.036% | 1.65 times | nearly all on one map: three at once of the two sounds of nature above |

The loudest moments last 0.02 to 0.75 s from the first cut frame to the last, and 10
to 170 ms of that is cut. None of the sounds in them is louder than its numbers say,
there are never more of a kind than the game allows, and one the game has let go of
is there only while it fades as the game asks.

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
  hand. The port's own side does with less: with `QUEUE_MS` at 40, 60 and 100 the
  whole game ran for one to four minutes, on one to four busy processors, without a
  dry spell, and so did the Windows program under Wine at 60 and 100. The rest is
  kept for real sound cards, sound servers and wireless headsets, which were not
  tried with less.

## What a player hears

The game's own calls to the sound device were taken down in runs of the whole game:
the menus, the campaign from its start for 45 minutes, a level that begins with a
drive, four games of two on a split screen (30 minutes), and an evening on six
speakers. They were then played into the device again one sound at a time, each as
one steady value and without the rooms. What comes out is then that sound's level,
and a separate program works out what it should be from the game's numbers alone.

| What a player hears | Compared with | Off by |
| --- | --- | --- |
| The menus, music, speech without a place, the player's own weapon | volumes and sends: 3,638 sounds, 125,065 stretches of 10 ms at rest | one step of 32,768 at most, but for 11 stretches |
| A weapon, a step, a voice at its place | direction, distance, walls: 2,143 sounds, 44,946 stretches | the same, but for 506 stretches |
| The same on six speakers, each speaker by itself | the same: 561 sounds, 40,937 stretches | the same, but for 8 stretches |
| A weapon at each distance | the game's rule, full level up to `near` and silence from `far`: the 56 kinds of sound heard at the most distances, up to 1,500 of them | in the middle 0.06 dB or less for 50 of them, 0.23 for the worst |
| Speech with music under it | both together against the sum of each alone, 8.5 s | 1 step of 32,768 at most |
| Two players on one screen | the level just before and after a sound goes over to the other player's ears, 21 times | 0.2 dB at most in 16; in the other five something besides the distance moved the level too, a fade for one |
| A vehicle or a shot that passes by | the pitch that comes out against the pitch the game asks for, five of them, in 772 stretches | nothing in the middle, 0.7 of a hundredth of a semitone in 95 of 100 |

In all the stretches that are further off a glide was still under way: each lies
within half a second of the level's last move.

A weapon that carries from 2 to 10 units is 8.5 dB down at 4 units, 15.6 at 6, 24.1
at 8 and 31.1 at 9. On a split screen each sound goes to the nearer player only, as
the game's own rule has it, and is heard at that player's distance. A vehicle that
came in at about 19 units a second and went off at about 22 fell by six and a half
semitones as it passed, as the game's formula has it for a speed of sound of 111.5
units a second.

A level that moves is on its way between the last number and the new one in 35,403
of 35,822 stretches (see [Gliding](#levels-and-the-way-to-the-speakers)). None of
this says how the console itself sounded: it shows that the port does what the
game's numbers ask.

**Every sound a level asks for.** The game's own list of sounds was taken down beside
the mix, in the campaign's early levels as a script plays them, and each sound was
followed from the moment the game took it on to its end:

| | Linux, 15 minutes | Windows program under Wine, 13 minutes |
| --- | --- | --- |
| Taken on | 19,069 | 10,442 |
| Heard to their end | 13,066 | 7,826 |
| Heard, and ended early by a rule of the game's: their source or their kind has too many, a fade, their thing gone, others that come first | 4,972 | 2,224 |
| Never given a voice, by a rule of the game's: one of the kind has just begun or too many play, no voice or stream free, others that come first, not in memory when due | 1,015 | 346 |
| Given a voice and not heard, heard in part without a reason, or played twice | none | none |

The rest were still going at the end. The first frame of a sound comes with the
game's hand-over, 6 ms later at most, and within two of the game's frames after it
was due. Three of the Windows program's sounds began later: their samples were in
memory, and the game itself held them back. Every gap inside a sound (154 and 27) is
a time when the program was held up on a busy machine, and the sound goes on as soon
as the game hands over its next piece.

In three system link games of two copies on two maps (a fight on foot, and one with
vehicles; Linux and the Windows program under Wine) the same was done for 3,723
sounds. None was lost, cut short without a reason or played twice, no sound had a gap,
and each began within two of the game's frames after it was due. On a split screen with
two and with four players, 6 minutes each, the same goes for 7,093 more, but for gaps:
the machine was so busy that the game came late with its next piece 362 times, and the
sound went on with it at once. Four players can use up the game's voices for a moment:
28 sounds found none free.

The game's limits are its own numbers: 36 voices for sounds of one channel and 40
streams for them, so four are spare for sounds that are still fading. It asks for a
fade of 0.1 s, and a stream is free again when that is over.

## From the mixer to the sound card

`output.c` gives the mixer's frames to one sink: the wave file, a host output, or
nothing. The host outputs are `pulse.c`, `alsa.c` and `output_windows.c`. Each
loads the system's library when it is asked for, so the program needs none of them
to start. `auto` tries the server, then the card, and says in one line which it
took.

**The queue.** The mixer never waits for the sound card. `host_output.c` keeps a
queue between the two: the mixer copies its frames in, and one thread hands them
to the system in pieces of 10 ms. The first frames wait until half the queue is
full, 100 ms, so the mixer or the card can be held up that long and nothing is
lost. When the card runs dry the queue fills to half again before it goes on. When
the queue is full the oldest frames give way. The system's library is asked to hold
the whole 100 ms: what still waits in the queue is no help while the thread that hands
it on is held up, as happens on a PC whose processors all draw. A sound is heard no
later for it: through a real sound server, 119 to 131 ms after it was mixed, with 50 ms
at the server as with 100. At the end of a run one line gives the dry spells and the
frames that gave way, if there were any (`sound: NAME output: N underruns, M frames
dropped`). In a run that a script drives or samples they come from the program being
stopped to be read, not from the port.

**How far behind.** `sound_output_behind` says how many frames after the mixer the
card plays: what waits in the queue and what the card still holds. On a clock of
the test's own it is right within 2 ms, with a card that runs fast or slow too,
and within a few seconds of a change of devices. A film's pictures go by it
(`port/library/README.md`). Nothing else is moved for it, so the game's sounds are
heard about 0.1 s after their pictures.

**The card's own clock** runs a little fast or slow beside the PC's. The queue's
level shows by how much, and the thread leaves out or repeats single frames, two
in 10 ms at most, spread evenly. A card 3,000 parts in a million off, far more
than real ones are, plays an hour without a gap. A player who changes to another
device gets that device's longer delay; the jump is not taken for a slow clock.

**A host that fails.** All calls into the system's sound library are made on the
queue's thread, so none can hold the game up for long:

- The start waits five seconds at most for an answer. A host that answers later is
  heard from then on.
- With no sound card, or with one that another program has to itself, the game
  starts all the same and the queue looks for one every second. It does the same
  after a write that fails: a headset pulled out, a server started again. The
  mixer goes on meanwhile, so the sound comes back where the game is by then.
- Only a library that is missing, or lacks the calls, ends it for the run
  (`unavailable, using silence`).
- The end waits for the queued sound and three seconds more. A thread that is
  still in the library then is left behind.

The whole game was played with a stand-in for the system's library whose card goes
away and comes back: as a sound server and as a sound card, gone for 2, 15 and 40
seconds, and in the Windows program under Wine, gone four times for up to 20, once
as a card that hangs. Each time the sound was back within 1.2 s of the card, 0.03 to
0.19 s behind the mix, so at the game's present place. No frame of the game waited
for a loss, and the same 50 sounds were asked for and mixed on all three. A game that
starts without any card and gets one 45 s later plays on it at once. One without a
sound library runs on in silence, and its sounds take their course and end as they
would.

The library is never unloaded, and the thread stays when an output closes: a
program that ends in the middle of either can fault. On Windows the calls come
from the runtime's one loader of the wave calls (`port/runtime/host_wave.h`).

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
device and stay. Each has a signal stack of its own, so that a stack overflow on
it is reported like any other fault.

On Windows both go before the program's other threads (`urgent.h`): there, threads of
one priority take turns on a busy processor, for some tens of milliseconds each, and
drawing or shader threads could so hold the sound up for longer than the card has.
As it comes, Linux lets no player's program raise a thread. It mostly lets one that
slept go first, but not always: in a game drawn by four processors that had other
work too, the thread that feeds the card was held up four times in nine minutes, for
52 to 144 ms. The card's 100 ms cover the two shorter ones and leave 47 ms of silence
in the others; 50 ms left 197.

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
lips. A sound that was asked for just before the driver held the game up begins when it
is back.

The graphics folder makes the two calls round every wait for the driver
(`port_stop_begin`, `port_stop_end`). Measured on two processors that had other
work, with no shader kept from an earlier start and one picture in 30 drawn, from the
title to the first level (3 minutes):

| | Gaps in the menus' music | The longest time in which no sound was handed on |
| --- | --- | --- |
| without, on a very busy machine | 18, 51.5 s in all | 23 s |
| without, on a quieter one | 4, 7.5 s | 6.5 s |
| with, on the quieter one, Linux; the Windows program under Wine | none; none | 0.15 s; 0.13 s |

In a split screen match for two under the same conditions, both forms run at the same
time, all sound stopped three times in the first 15 seconds without it, for 5.9 s at the
longest, and not once with it. With it the sound also went on through one stop of 15.7 s
in a match for four (18.7 s in the Windows program under Wine) and one of 24.7 s in a late
campaign level. What stays silent is a stop before the game has begun its first sounds: in a
system link match of three copies the first 9 to 16 seconds on each of them, in which the
match itself had moved on by about one second.

## Six speakers

With `CHANNELS` unset the output asks the system how many speakers its default
device has: the server for its channel map, the kernel's library for the card's
channels and their map, Windows for the format it mixes in. Six are the front
pair, the centre, the low frequency and a rear or side pair; everything else gets
the pair. The device answers the game's question about the speakers by that, as the
console did by its own setting, and the game then sends its sounds as it does for
that many. A change of the speakers counts from the next start on. A card without
a server that could play six says so even when only two are plugged in;
`CHANNELS=2` helps there.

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
console's own reserve: the port neither adds to it nor takes from it. Three runs of
the whole game from start-up through the menus into a level, 330 to 420 s each, on
56 processors:

| Load of the machine | Pictures, drawn by the processor and not by a graphics card | Longest time between two of the game's sound updates | The same while the level loaded | Music dry |
| --- | --- | --- | --- | --- |
| 25 to 31 | all | 0.37 s | 0.37 s | never |
| 70 to 88 | one in ten seconds | 0.35 s | 0.35 s | never |
| 70 to 79 | all | 0.87 s | 0.52 s | 10 times, 1.05 s in all, none while the level loaded |

In the longest of these the game's own thread worked for 0.1 s and waited for the
rest. So the reserve outlasts a level's loading, and a gap in the music means that
the program was held up: by other programs, by pictures the processor has to draw
beside them, or by a script that stops the program to read it (11 times a run and
more).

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

A talk of 57 s with hardly a pause, sent as the game sends it over made-up networks,
six times each:

| Network | Breaks inside words | Sound that waits, on average |
| --- | --- | --- |
| each send up to 5, 30 or 60 ms late | none, none, 0.2 in a talk | 0.09 s |
| up to 100 ms late | 1.5 | 0.12 s |
| up to 200 ms late | 3.3 | 0.15 s |
| good, but nothing comes for 0.7 s once | that one | 0.18 s |

**Where the line is.** `port/online` has everything from the microphone to these
four calls: the headset, the voice mask, the packing for the network, the order in
which the pieces come, and who may be heard. This folder has everything from the
calls on: the queue, the way to the speakers by the bins, and the mix. So a
voice that is wrong before the calls is `port/online`'s, one that is wrong after
them is this folder's.

Two copies of the game on one PC, the first with a made-up voice as its microphone,
the second without a headset. The second copy's mix, with everything else that sounds
in it, was compared with the voice that went into it, on Linux and in the Windows
program under Wine:

| | Lobby | In a map, 2.3 to 8.6 units from the talker, the listener turning all round |
| --- | --- | --- |
| From the microphone to the mix | 0.15 s in the middle | 0.13 to 0.16 s |
| Its loudness beside what the game's bins ask | the same in the middle, 0.09 dB off at most | 0.06 to 0.16 dB off in the middle; 0.5 beyond 8 units, where the level is louder than the voice |
| Left beside right | the same in the middle, 0.10 dB off at most | 0.10 to 0.35 dB off in the middle; 1.2 beyond 8 units |

The bins themselves were worked out again from where the two players stood, and are
the game's within 0.4 dB. Within 8 units the level's own sounds lie 3 to 8 dB under
the voice in the middle. Where they are far over it they hide it: single quarters of
a second are up to 5 dB off. The sound card gets that mix sample for sample. The
packing on the way from the microphone takes 1.0 dB, and the loudness follows in every
20 ms at 0.97 of 1. The pitch is the same, and half of that with the game's voice mask.

With two players who talk at the same time, in games of three copies, both voices are
at the level the game asks, on two speakers and on six, where each speaker was compared
by itself. Their words broke up 39 times in 190 s, for 0.9 s in all, on a machine so busy
that the programs stood still for up to 0.3 s now and then.

**The team's radio.** Two copies in a game of teams, the talker with the white button
held: the listener's list of bins changes from the talker's place to the front pair
and the centre at full level, near and far, and the mix is 0.07 to 0.15 dB off that in
the middle. It stops after 10 s, the game's own limit.

**Lost datagrams.** The engine in `port/online` holds the pieces after a lost one back
for 0.2 s, unless the talk is about to run dry: it asks `sound_voice_left` how long the
speakers have sound left. Its own code for the order of the pieces, the codec and this
folder's queue, together over made-up networks, twelve talks of 57 s each, say what the
question saves:

| Network | Silence inside words in a talk, without the question | as it is |
| --- | --- | --- |
| up to 5 ms late, 1 datagram in 100 lost | 0.32 s | 0.05 s |
| up to 60 ms late, 1 in 100 lost | 0.35 s | 0.10 s |
| up to 60 ms late, 3 in 100 lost | 0.30 s | 0.05 s |
| up to 100 ms late, 5 in 100 lost | 0.19 s | 0.05 s |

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
  round. Before that a voice went on up to 1.6 s too far and in the middle of a block,
  which is a loud noise.
- The game asks for the speakers once, when it starts. It has no screen for them, so
  the PC's own setting decides, and a change counts from the next start.

**Calls that no level reaches.** The game's code can also make these, but nothing in
its 30 maps leads there, so only the tests hold them: a buffer's samples locked and
its place set (for a sound effect with a curve; the maps carry one and none uses it),
and a buffer asked for its state, stopped, or given new levels for its bins (for a
sound that keeps a voice to itself; the game never asks for one). Buffers and the
device are given back only by the game's own shutdown.

## Files

| File | What it does |
| --- | --- |
| `device.c`, `common.c`, `state.h` | the device, its lock and its records |
| `buffer.c`, `stream.c`, `decoder.c`, `effects.c` | the game's calls on buffers, streams, the music's decoder object and the rooms |
| `mixer.c` | the clock, and the mix from the voices to 16 bits |
| `waits.c`, `waits_game.cpp` | the sounds kept going while the graphics driver holds the game's thread |
| `samples.c`, `modulation.c`, `filter.c`, `environment.c`, `routing.c` | a voice: its samples, oscillators and envelope, filters, place, and way to the speakers |
| `reverb.c` | the rooms |
| `wave_file.c` | recording the mix to a wave file |
| `output.c`, `host_output.c`, `pulse.c`, `alsa.c`, `output_windows.c` | the outputs and their queue |
| `urgent.h` | the priority of the sound's two threads |
| `music.c`, `music_linux.c`, `music_windows.c` | the music |
| `voice_source.c` | the players' voices |

The device is C, built with the compiler's flags in `test.py`, which `port/link.py`
reads too when it links the whole game.

## Build and test

    python3 -P port/sound/test.py

It needs clang for both 32-bit targets, LLVM's symbol reader, GNU objcopy and the
32-bit C library. The Windows part also needs Wine and the Windows build's tools
(`port/link/README.md`); without them it is left out, and a line says so. `--through
mixer` runs less, `--baseline` only lists the calls. No sound card is needed: every
output plays into stand-ins of the system's libraries (`outputs_test_library.c`),
which keep a card's pace, run fast or slow, stall, fail and go away as they are told.
The whole test takes three to thirteen minutes, with the load of the machine. Its log, its
summary and its wave files are in `build/port/sound/`.

| Part | What it holds the device to |
| --- | --- |
| startup to effects, game | each call by itself, and the game's own sound driver on the device |
| mix, processing | every sample against a second working in Python |
| host outputs, device clock, device order | every frame arrives once, in order, without a gap: slow, fast, lost and late hosts, changes of devices, the delay the queue tells (`follow_test.c`, on a clock of its own), three devices in one program |
| six speakers, host speakers | each speaker's own sound, in each system's order; what the system says it has |
| positions, room sends, gliding gains, gliding levels | every sample of a sound that is placed, moved, turned down or cut off |
| full scale | a mix louder than 16 bits hold is the voices' sum, cut flat |
| the rooms' echo | level, delays, decay, and no copy that stands out |
| the game's numbers | each number over the range the game uses, against what it stands for |
| music, voice source, sound threads | the container and the decoder; the talkers, their start, their queues when the voice comes late, their levels and how those move; a stack overflow on each thread, and its priority on Windows |
| the game's waits | when the clock's thread steps in for the game, for which thread, and that the two never run at once |

## Not done

- Nobody has compared the port with a console, by ear or by a recording. A recording
  of the opening scene from a console would settle the cut at full scale, the lowest
  tones, the rooms, the rear speakers and what two speakers get of them.
- The console's own effects program is not run (see [Rooms](#rooms)).
- The outputs were tried with a real sound server, but not at a real sound card, a
  wireless headset or six speakers.
