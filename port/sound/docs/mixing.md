# How a sound is mixed

What is known of the console's sound hardware and what is the port's own choice, then a sound's way from its samples to
the speakers.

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
  ([its limits](../../../src/sound_driver_channel_properties.cpp)). A sound the game gives no pitch
  plays at its own rate.
- Between two samples the mixer draws a straight line, also over the edge of a loop
  or of two packets.

## Levels and the way to the speakers

The game writes a level in hundredths of a decibel, `2000 * log10(gain)`
([conversion](../../../src/sound_driver_voices_and_fades.cpp)). At -6400 and below it is silence, at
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

Only a voice made for it is placed ([the game's set-up](../../../src/sound_driver_voices_and_fades.cpp)).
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
speakers as the root of their squares ([its levels](../../../src/sound_driver_channel_properties.cpp)),
and on two speakers its own sends move a sound from behind to the front as loud as
it is ([its sends](../../../src/sound_stream_codecs.cpp)).

**The centre** is added as it is, at 0.7071 to each side. The game reckons with that:
it gives the same line of speech 10 dB less at the centre on two speakers than on
six. A player's voice in the lobby and over the team's radio has one list for all
speakers, the front pair and the centre at full level, so two speakers play it at
1.71 times its level.

## Filters, oscillators and envelopes

**The low-pass** is the loop of two integrators that the game's two numbers belong
to ([their writers](../../../src/sound_filter_coefficients.cpp),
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

[The game's writers](../../../src/sound_driver_channels.cpp) give the clocks, the ranges and
the units.

## Rooms

The game programs two rooms, for the place the player is in and the one before it,
and fades between them ([its writer](../../../src/sound_driver_channels.cpp)). A sound reaches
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
