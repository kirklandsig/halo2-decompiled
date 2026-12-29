# How a sound is mixed

What is known of the console's sound hardware and what is the port's own choice, then a sound's way from its samples to
the speakers.

## What the port knows and what it chose

The mixer calls one playing sound a *voice*. A *bin* is a numbered destination
for sound. A *send* gives a bin and the level at which a voice feeds it.
A *room* adds the echoes of the player's surroundings. A *return* carries
the echo back to a speaker. An *input buffer* mixes the sounds sent to it
and sends the result on through its own bins.

There is no console recording here to compare with. The tests check the mix
against the numbers the game gives the device. Where the game leaves a choice
to the hardware, the port follows public descriptions when it can.

**From the game's numbers:** pitch, volume, every send's level, the low-pass, a
source's highs behind a wall, a room's level, delays, decay and highs, the
radio's level and equalizers, the oscillator, the envelope, and the times at which
the game is told that a sound is over. [The sound tests](../README.md#build-and-test)
check each of them.

**From public descriptions of the console's hardware:**

- The console sums its voices in 32 bins of 24 bits, and a signal processor makes
  six channels of them ([the sound hardware](https://xboxdevwiki.net/APU)). That
  processor's family replaces a result that is too large by the largest number of
  its sign ([its manual](https://ecse.rpi.edu/courses/CStudio/dsp56303/56300fm.pdf),
  3.2.6.2). So the port **clips each speaker's sum to the range -32,768 to
  32,767**. It leaves the other speakers alone. Each bin has a headroom setting
  from 0 to 7. Each step halves its level. The game starts every bin at 0.
- Neither the description nor the game's code takes anything out of the lowest
  tones, so the port **keeps what lies under 10 Hz**. Two sounds of nature in the
  game's data have most of their level under 20 Hz.

It is not known what the console's analogue output did with the lowest tones, nor
whether it cut a bin before the bins were added up. The port cuts once, at the end.

**The port's own choices,** where neither the game nor a public description says
what the hardware did:

- how a [placed sound](#placed-sounds) is shared between the front and rear
  speakers, how those shares are combined on two speakers, and how much of the
  centre and a room's rear returns each speaker gets;
- that a level the game moves glides to its new value, and for how long;
- the shape of a room's echo: how many returns there are and where they fall (the
  game's numbers set its level, delays, decay and highs);
- the curve that distorts [speech by radio](#speech-by-radio), and with it how rough
  and how loud such a line is;
- the oscillators' wave, the straight rise and fall of the envelope, and the
  peaking filter;
- the straight line between two samples of a sound played at another rate;
- how much sound to keep ready for the card ([the output queue](output.md)).

## Samples and pitch

- Whole samples are 8 bits unsigned or 16 bits signed, in one or two channels.
- The game's compressed form (ADPCM) uses 36 bytes per channel for 64 frames
  (`samples.c`). Each channel has a four-byte header with a 16-bit first
  sample, a one-byte step index and one unused byte. The next 32 bytes per
  channel hold 63 four-bit steps, low half first. The last high half is unused.
  The channels take turns every four bytes
  ([public description of the steps](https://www.cs.columbia.edu/~hgs/audio/dvi/IMA_ADPCM.pdf#page=31),
  section 6.2).
- A pitch counts from the mixer's 48,000 frames a second and not from the sound's
  own rate. The playback rate is `48000 * 2^(pitch / 4096)` frames a second.
  [The game](../../../src/sound/sound_driver_channel_properties.cpp) starts from
  -501 for a sound recorded at 44,100 frames a second, -4597 for 22,050 and
  -2396 for 32,000. A sound the game gives no pitch plays at its own rate.
- Between two samples the mixer draws a straight line, also over the edge of a loop
  or of two packets.
- Some of the game's recordings begin in the middle of a wave, so such a sound
  starts with a click. Others lie off the middle as a whole, and so does the mix
  while several of them play. The port plays both as they are.

## Levels and the way to the speakers

The game writes a level in hundredths of a decibel, `2000 * log10(gain)`
([conversion](../../../src/sound/sound_driver_voices_and_fades.cpp)). At -6400 and below it is silence, at
0 full level. The mixer multiplies the gains of the voice and the send,
including the headroom of both the voice and the bin. It adds the samples
in floating point and converts the sums to 16 bits at the end.

| Bin | On two speakers |
| --- | --- |
| 0 or 6, 1 or 7: front left, front right | that side, 1; for a sound that has a rear bin too, see [Placed sounds](#placed-sounds) |
| 2: centre | 0.7071 to each side |
| 3: low frequency | 1/2 to each side |
| 4 or 8, 5 or 9: rear left, rear right | that side, 0.7071; for a sound that has a front bin too, see [Placed sounds](#placed-sounds) |
| 10: the rooms' send | nothing by itself |
| 13: speech by radio | what the input that reads the bin makes of it, behind [the distortion](#speech-by-radio) |
| 14: the curves the game plays into itself | 1/2 to each side |
| 11, 12, 15 to 30 | what the inputs assigned to that bin make of it |
| 31 | the voice a stream is given to, with that voice's level, place and room |

A voice's list holds up to eight sends (`sound_set_bins` in `common.c`).
A mono sound goes to every bin in the list. A stereo sound sends its left and
right channels alternately, in the list's order. An empty list gives silence.
With a null list, a stream goes to its assigned input buffer if it has one.
Otherwise the sound goes to the front pair.

**Gliding.** The game moves its levels and places once a frame. A step there would
be heard as a click, or as a rattle while something moves, so each path to a
speaker changes level in a straight line. The glide normally lasts as long as the
interval since the voice's last move. At a steady pace it ends as the next move
begins. After more than three game frames at rest, or more than half a second, the
glide takes one game frame. The limits are 256 output frames at least and half a
second at most. A sound that starts, or starts again, has its own level from its
first frame, even if the previous sound is still dying away in the same input
buffer (bin 31).

For [another player's voice](voices.md) nearby, the game names four of five
speakers and leaves out the quietest. Which speaker it leaves out changes as
the listener turns. `voice_source.c` keeps each speaker in the same place in
the talker's list. Its level glides down to zero when the game leaves it out
and back up when the game includes it again.

## Placed sounds

The mixer places a sound by its position only when the buffer has the flag
`DSBCAPS_CTRL3D` ([the game's set-up](../../../src/sound/sound_driver_voices_and_fades.cpp)).
The game keeps track of each player's position and direction. It gives the
device the sound's position relative to the player who hears it, so the
device's listener never moves. The game also
works out how a sound falls off with distance, its cone and its Doppler shift, and
gives them as levels and pitches. It sets the device's own distance and Doppler
rules so that they do nothing.

With `p` the sound's direction along the listener's right and `q` along its front,
the left and right shares are `sqrt((1 - p) / 2)` and `sqrt((1 + p) / 2)`, the front
and rear shares `sqrt((1 + q) / 2)` and `sqrt((1 - q) / 2)`. The four products
squared add up to one, so a sound has the same power wherever it is.

**On two speakers** the front and the rear share of a side come out of one speaker. Added up as they
are they would be up to 1.41 times the sound's level, since both carry the same samples. The port takes
the root of their squares added up, which leaves a side its left or right share: a placed sound is as
loud on two speakers wherever it stands, and never louder than the game's number. The same goes for a
sound of one channel that the game shares among the speakers itself, and for another player's voice in
a map; a side of it that has only a rear bin keeps that bin's level. Two of the game's own rules agree
with it: it counts a sound at four speakers as the root of their squares
([its levels](../../../src/sound/sound_driver_channel_properties.cpp)), and on two speakers its own sends
move a sound from behind to the front as loud as it is
([its sends](../../../src/sound/sound_stream_codecs.cpp)).

**The centre bin** goes to each side at 0.7071. The game has separate centre
levels for stereo and surround. For a source with speaker mode `_sound_speakers_center`
(which uses the centre and low-frequency bins on surround), `add_source_mixbins` in
`sound_stream_codecs.cpp` sends half the gain to each front speaker on stereo (when four
slots remain), bypassing the centre bin. When the game sends another player's voice evenly to
the speakers, it gives the front pair and the centre the same sound at full
level. On two speakers each side then gets 1 + 0.7071 times that level.

## Filters, oscillators and envelopes

**The low-pass** is the loop of two integrators that the game's two numbers belong
to ([their writers](../../../src/sound/sound_filter_coefficients.cpp),
[public description](https://ccrma.stanford.edu/~jos/svf/)): `band += step * (x -
low - damping * band)`, then `low += step * band`. The step is `2 * sin(pi * corner /
rate)`, written as a logarithm of 4,096 steps an octave, and the damping is the
resonance's inverse. At the game's highest corner, 8,000 Hz, the step is 1.
With no resonance every sample then comes out as it went in. The default
cutoff for placed voices is 8,000 Hz. The game can change it with the mix
(`sound_driver_voices_and_fades.cpp`). The other form is a
[peaking filter](https://www.w3.org/TR/audio-eq-cookbook/), and a sound of one
channel can have both. A filter works after the resampling and before the sends.

**The oscillators** run at 1,500 steps a second. On number 0 a depth of 16 moves the
filter's corner by an octave or the level by a decibel. On number 1 each unit of
depth moves the pitch by up to 32 of the 4,096 pitch steps in an octave.

**The envelope** counts 93.75 steps a second, 512 frames each: a rise at the start,
and a fall after the game lets go of a sound.

The game sets the [oscillators](../../../src/sound/sound_driver_channels.cpp) and
the [envelope](../../../src/sound/sound_stream_codecs.cpp). The mixer applies both
in `modulation.c`.

## Speech by radio

The scripts of ten levels play some lines by radio. The game sends them through a low-pass at 1,200 Hz to
bin 13. There one of the console's effect programs distorted the sound. The game describes the effect in seven
numbers ([its writer](../../../src/sound/sound_transmission_and_effects.cpp)): a level, and three for each of two equalizers,
one before the distortion and one behind it: the frequency in the middle of its band, the gain there, and its quality.
The lower the quality, the wider the band. The lines by radio ask for a level of 0.25 or 0.2,
for 30 dB less around 120 Hz before the distortion and for 30 dB less around 80 Hz behind it. The input that reads the
bin plays to all six speaker bins at full level.

`distortion.c` uses these numbers. What the console's program did to the wave between the two equalizers is not known.
The port makes `x / sqrt(abs(x) + 1/256)` of each sample `x`, where 1 is full scale. That gives the speech overtones
above the low-pass and leaves a line about as loud by radio as without. The 1/256 is the port's own choice. It keeps
the gain at 16 or less: without it the gain would grow without end toward silence, and the least noise in a pause
would be heard. Wherever the wave crosses zero, the curve makes a steep edge of it. That is the rasp of the line and no
click of the mixer.

## Rooms

The game programs two rooms, for the two places nearest to the player, and fades each in and out
([its writer](../../../src/sound/sound_driver_channels.cpp)). A sound reaches them through bin 10, a placed one whole,
whichever way the listener looks. Each room comes back through four returns, two in front and two behind, whose levels
the game sets.

**What stands between.** The game gives each placed voice two losses
(`environment.c`). *Obstruction* reduces the highs on the direct path to
the speakers alone. *Occlusion* reduces the highs on both the direct path
and the path to the rooms. It reduces the lows on both paths by a quarter
as many decibels. The low-pass uses 5,000 Hz as the reference for the highs. The low-pass
[glides](#levels-and-the-way-to-the-speakers) to its new setting: a sound that is
suddenly in the open would click.

**The echo** (`reverb.c`) is a network of eight delay lines whose ends are mixed and
fed back ([public description](https://www.dsprelated.com/freebooks/pasp/FDN_Reverberation.html)).
In front of them four short all-passes make one click a train of dozens, so a
footstep never comes back as a second footstep. The early reflections are four such
trains for each speaker. The game counts the delay before the late echo from
the first early reflection. It sets the echo's level and the time it takes to
fall by 60 dB. For the high frequencies it also sets a reference frequency and
a ratio to multiply the decay time by. The four returns have different echoes.
A room at -64 dB or less is emptied at once. Reloading the effects empties both.

The console ran the game's sound processor program to make the echo.
The port makes its own echo in `reverb.c`. It keeps the effect settings
that the game reads and writes in a table (`effects.c`).

## What the mix costs

In a fight with 25 voices at once the mix takes some 9 million instructions a
picture on 64-bit ARM, or fewer: they were counted with a block at every change
of a sound. By the lines of the source they go to:

| Part | Share |
| --- | --- |
| each sound's gains and routes, and the inputs that sounds play into (`routing.c`, `bus.c`) | 24 % |
| the packed samples (`samples.c`) | 17 % |
| adding each sound to the speakers, the inputs and the rooms (`sums.c`) | 17 % |
| sounds of another rate or pitch (`sound_mix_span` in `mixer.c`) | 17 % |
| the rooms' echo (`reverb.c`) | 10 % |
| what stands between (`environment.c`) | 7 % |
| filters, packets, the game's calls, the cut to 16 bits | 9 % |

With an output open, the mixer renders at most 256 frames per block.
**Every block, however short, costs every playing sound a fresh calculation
of its gains.** A call that mixes ends a block. In such a fight the game makes
some 70 calls a picture, in bursts of a few milliseconds, and more than half
ask a stream's status, set what is set already, or give a deferred position.
So the device limits which calls mix:

- One that starts, stops or feeds a sound mixes everything that is due (`sound_lock_and_mix`).
- Calls such as setting the pitch or asking for a buffer's status mix when at least
  32 frames are due or a flush is due (`sound_lock_and_mix_if_step_due`).
- A call that sets the volume, filter or envelope takes the lock first
  (`sound_lock_without_mixing`). Only a change calls `sound_mix_if_step_due`.
  A deferred position waits for `CommitDeferredSettings`.
- A stream's status mixes if a packet or a flush may have ended. With an
  oscillator varying the pitch of a playing packet, it always mixes
  (`may_have_ended` in `stream.c`).

Where the blocks end is heard nowhere. The mixer checks at the end of each
block whether a filter has finished ringing. It stops the filter when the sum
of the absolute values it keeps falls to a millionth of one 16-bit sample step
or less (`filter.c`). Changing where blocks end can therefore change the last
bit of a sample: in seven minutes from four levels, 18 samples of 43 million
differed, each by one such step.

**The sums.** A placed sound goes to four corners with a gain each. On two speakers all four go into one sum, and one pass
over the samples adds them. On six, the front pair and the rear pair have a sum each, and a pass adds only corners of one
pair that follow each other in the voice's list. The two sides of a frame go through a pass side by side (`add_corners` in
`routing.c`). `same_samples_test.c` holds it to the same bits as one gain after the other.
