# How a sound is mixed

## One packet

Follow [a shot or a scripted line](../README.md#how-it-works) in ADPCM, the game's packed sample format.

1. [`c_adpcm_codec::get_packet`](../../../src/sound/sound_stream_codecs.cpp) points into a chunk in the
   game's sound cache. [`submit`](../stream.c) queues that packet. The samples stay in the cache.
2. [`render`](../mixer.c) asks each stream for its part of the next block. In [stream.c](../stream.c),
   follow `sound_stream_mix` through `play_step` to `play_packets`. It calls `sound_mix_span` in
   [mixer.c](../mixer.c) to read [the samples](../samples.c) at the voice's pitch.
   Back in `play_step`, the filter and envelope shape the sound.
3. [`sound_stream_route`](../routing.c) sends the result to the speakers, rooms or input buffers.
   [`sound_bus_mix`](../bus.c) mixes the inputs, then the [rooms](#rooms), then their returns.
   When a stream feeds a 3D buffer, [bus.c](../bus.c) calls `sound_route_paths` again with the buffer as the source.
   Follow [`spatial_gains`](../routing.c) for the angle and [`sound_ear_filter`](../ears.c) for the two ears.
4. Back in `render`, `quantize` rounds each speaker's sum to a signed 16-bit integer and clips
   it at either limit. [`sound_output_write`](../output.c) takes the [finished frames](output.md).

For example, send a sample of 16,000 to the front left alone at -6 dB. With no other change
to its level, [`sound_level`](../routing.c) gives a gain of `10^(-600 / 2000)`.
After rounding, the stereo frame is `(8019, 0)`.

**To try mono in a fork**, average the speaker sums in `render` just after `sound_bus_mix`.
Give each speaker that average before `quantize`. For two speakers use the left and right
values in `mix->dry`. For six include `center_low` and `rear` too. This keeps the output format.
A stereo pair of 12,000 and -2,000 becomes 5,000 on both sides.

### When a stream ends

The [game's driver](../../../src/sound/sound_driver_channels.cpp) has room for two packets
per stream. After a batch, `Discontinuity` tells the device that the stream can go idle
after the last packet. Another packet can follow. The last round of a loop ends when the
game stops supplying chunks.

The mixer writes the result when a packet ends. `DirectSoundDoWork` delivers pending callbacks
in order, including those for packets that finish during the call. Even a cached ADPCM chunk too
short for a single sample takes its turn in the queue. Its callback lets the game unlock the chunk and move on.
Refusing the packet would make the game try the same chunk again on each update.

[`sound_stream_flush`](../../../src/sound/sound_stream_flush.cpp) resumes a held stream
before starting its fade. A packet that finishes during the fade succeeds. At the end of
the fade the mixer returns the rest as failed. When a level ends, the driver halts every
channel. The synchronous flush delivers even the pending callbacks before the driver
releases the remaining chunks.

For a menu pause, [the game](../../../src/sound/sound_playback.cpp) leaves classes marked
`plays_through_pause` running. It pauses the two looping impulse buffers at their cursors.
For other voices it resets the stream and keeps the chunks for the restart. ADPCM resumes
at the requested offset or backs up to leave [72 bytes if possible](output.md#what-the-game-may-rely-on).
The [music decoder](music.md) ignores that offset.

## What the port knows and what it chose

The mixer calls one playing sound a *voice*. A *bin* is a numbered destination
for sound. A *send* gives a bin and the level at which a voice feeds it.
A *room* adds the echoes of the player's surroundings. A *return* carries
the echo back to a speaker. An *input buffer* mixes the sounds sent to it
and sends the result on through its own bins.

Replaying the game's calls through the console library in an emulator
gave the music's starting point, the radio equalizers' bandwidth, the
early reflections, the units of voice headroom and
[how walls and the echo affect high tones](#rooms).

**Measured on a console.** In October 2026 [raddad772 described tests on a real
console](https://github.com/xemu-project/xemu/pull/3105) that read back what the
sound chip wrote. From there the port has

- how the chip reads an ear filter's weights: as small floating-point numbers. The
  [levels at each ear](#placed-sounds) below are calculated from the weights the original
  library gives the chip, read that way. The port uses its own short filters to come
  close to them;
- [the curve between samples](#samples-and-pitch);
- [a voice's peaking filter, the two oscillators' waves and the shape of a fade-out](#filters-oscillators-and-envelopes).

The same tests give a volume's gain as straight lines between whole decibels, and one line from
−48 dB to silence at −63 dB. The port still uses an exponential down to −64 dB.

**From the game's numbers:** pitch, volume, every send's level, the low-pass, a
source's highs behind a wall, a room's level, delays, decay and highs, the
radio's level and equalizers, the settings of the oscillators and envelope, and the
rules for returning a packet. [The sound tests](../README.md#build-and-test)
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

It is not known what the console's analog output did with the lowest tones, nor
whether it cut a bin before the bins were added up. The port cuts once, at the end.

A recording from the console's speakers would still help check how often
the final mix clips.

**The port's own choices,** where neither the game nor a public description says
what the hardware did:

- how much of the center and a room's rear returns each speaker gets;
- that a level the game moves glides to its new value, and for how long;
- how a room spreads a click in time and builds the late echo from delay lines;
- the curve that distorts [speech by radio](#speech-by-radio), and with it how rough
  and how loud such a line is;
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
  own rate. The mixer limits pitch to −32,767 through 8,191 before calculating the
  rate, `48000 * 2^(pitch / 4096)` frames a second.
  [The game](../../../src/sound/sound_driver_channel_properties.cpp) starts from
  -501 for a sound recorded at 44,100 frames a second, -4597 for 22,050 and
  -2396 for 32,000. A sound the game gives no pitch plays at its own rate.
- **Between samples, measured on a console.** The chip fits a seventh-degree
  Lagrange polynomial through eight samples. It takes the sample at or just before
  the position, three before that and four after it. Each weight rounds to a
  multiple of 1/65,536. Halfway across, the weights on either side, nearest first,
  are 1,225, −245, 49 and −5 divided by 2,048. A position on a sample gives that
  sample unchanged.
  The mixer uses a table of 960 positions per sample. This includes every
  position it needs for a 22,050 Hz recording at its own pitch. Between
  rows it takes a straight line in each weight. The last four weights
  at a position are the first four in reverse order at the same distance
  from the other end. Keeping only those first four as floats takes 15 KiB
  plus 16 bytes including both ends. The mixer multiplies four samples at once and uses
  the same weights for both sides of a stereo sound. For mono input that fits in
  one chunk it converts each sample once and reuses it in the neighboring curves.
  It wraps the neighbors around a loop, reads ahead into queued packets and saves
  the last three samples before returning a packet. Outside the recording
  the neighbors are silent. The curve keeps more high tones and reduces
  the mirror image that a straight line adds above them.
- Some of the game's recordings begin in the middle of a wave, so such a sound
  starts with a click. Others lie off the middle as a whole, and so does the mix
  while several of them play. The port plays both as they are.

## Levels and the way to the speakers

[`sound_driver_channel_update`](../../../src/sound/sound_driver_channel_properties.cpp) sets
the stream's volume, pitch and routes. The [music level](music.md#music-volume) already
contributes to the gain of a music track by then.

The game writes a level in hundredths of a decibel, `2000 * log10(gain)`
([conversion](../../../src/sound/sound_driver_voices_and_fades.cpp)). At -6400 and below it is silence, at
0 full level. A buffer or stream loses its headroom in the same units
before the mixer converts the volume to a gain. A sound with no position
or input starts with 600 (6 dB) of headroom. The game sets it to zero.
A bin has its own headroom in bits. The mixer multiplies the gains of
the voice, the send and the bin. It adds the samples in floating point
and converts the sums to 16 bits at the end.

| Bin | On two speakers |
| --- | --- |
| 0 or 6, 1 or 7: front left, front right | that side, 1; for a mono sound with a rear bin too, see [Placed sounds](#placed-sounds) |
| 2: center | 0.7071 to each side |
| 3: low frequency | 1/2 to each side |
| 4 or 8, 5 or 9: rear left, rear right | that side, 0.7071; for a mono sound with a front bin too, see [Placed sounds](#placed-sounds) |
| 10: the rooms' send | nothing by itself |
| 13: speech by radio | the input routes the speech to the speakers after [distortion](#speech-by-radio) |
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
begins. After more than three commit intervals at rest, or more than half a second, the
glide takes the time between the last two commits. The limits are 256 output
frames at least and half a second at most. A sound that starts, or starts again, has its own level from its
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
gives them as levels and pitches. At startup the game calls `DirectSoundUseLightHRTF4Channel`.
Sounds without a place keep their own speaker levels and skip the ear filters.

**Direction.** [The mixer](../routing.c) measures how far the sound lies to the
listener's right and how far ahead. These two distances give the angle. A sound
to the right stays at 90° as it rises. A sound directly overhead, underfoot
or at the listener's position uses the angle straight ahead. The full distance,
including height, still counts for the level.

**On two or six speakers** the delay and tone at each ear tell the player
where the sound came from. A shot 90° to the right reaches the left ear
30 frames later, about 0.6 ms. The bass is about 4 dB quieter there than
at the right ear. Between 4 and 8 kHz the difference is about 21 dB.
Straight ahead or directly behind, both ears hear the same thing.

**What the console plays.** Each band gives the change in dB from the same
noise without a place, with no loss from distance, calculated as
[described above](#what-the-port-knows-and-what-it-chose). The headings give the
upper edge in Hz, starting at 40 Hz. The delay is in frames at 48 kHz.

| Angle, ear | 125 | 250 | 500 | 1,000 | 2,000 | 4,000 | 8,000 | 12,000 | 16,000 | 20,000 | Delay |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0°, both | −7.5 | −7.6 | −7.8 | −8.4 | −8.7 | −9.3 | −11.9 | −11.9 | −9.9 | −17.0 | 0 |
| 15°, near | −6.8 | −6.8 | −7.0 | −7.2 | −7.3 | −7.3 | −9.6 | −10.1 | −6.7 | −12.1 | 0 |
| 15°, far | −8.0 | −8.1 | −8.5 | −9.6 | −10.3 | −12.0 | −15.1 | −15.2 | −15.4 | −23.9 | 5 |
| 30°, near | −6.2 | −6.2 | −6.1 | −5.9 | −6.0 | −6.0 | −7.7 | −9.3 | −9.6 | −11.6 | 0 |
| 30°, far | −8.2 | −8.3 | −9.0 | −11.3 | −12.3 | −14.5 | −19.6 | −20.1 | −20.5 | −28.9 | 12 |
| 45°, near | −5.7 | −5.7 | −5.6 | −5.2 | −5.1 | −5.6 | −7.0 | −7.8 | −11.8 | −10.2 | 0 |
| 45°, far | −8.2 | −8.4 | −9.1 | −11.7 | −15.7 | −16.7 | −22.8 | −24.5 | −26.2 | −34.4 | 18 |
| 60°, near | −5.5 | −5.4 | −5.3 | −4.8 | −4.9 | −6.1 | −6.7 | −6.8 | −12.5 | −11.5 | 0 |
| 60°, far | −8.5 | −8.7 | −9.1 | −10.7 | −16.7 | −18.9 | −25.8 | −28.8 | −30.5 | −39.1 | 22 |
| 75°, near | −5.4 | −5.3 | −5.1 | −4.6 | −5.1 | −7.6 | −6.0 | −5.1 | −10.8 | −7.1 | 0 |
| 75°, far | −9.0 | −9.0 | −9.1 | −9.7 | −12.4 | −23.6 | −27.7 | −31.1 | −35.3 | −42.2 | 28 |
| 90°, near | −5.2 | −5.1 | −4.9 | −4.4 | −4.9 | −9.1 | −5.4 | −4.4 | −7.6 | −6.9 | 0 |
| 90°, far | −9.1 | −9.1 | −9.2 | −9.4 | −10.7 | −17.1 | −26.2 | −28.1 | −30.5 | −38.4 | 30 |
| 105°, near | −5.5 | −5.4 | −5.1 | −4.5 | −5.2 | −10.7 | −5.8 | −4.7 | −7.5 | −9.4 | 0 |
| 105°, far | −9.0 | −9.0 | −9.2 | −9.8 | −12.7 | −23.7 | −25.7 | −28.7 | −35.1 | −39.4 | 28 |
| 120°, near | −5.9 | −5.9 | −5.6 | −4.9 | −5.4 | −11.3 | −6.9 | −6.8 | −12.6 | −14.3 | 0 |
| 120°, far | −8.8 | −8.9 | −9.4 | −11.1 | −17.6 | −19.8 | −26.7 | −27.6 | −36.7 | −38.9 | 22 |
| 135°, near | −6.7 | −6.6 | −6.2 | −5.5 | −6.1 | −11.1 | −9.6 | −10.4 | −18.7 | −20.7 | 0 |
| 135°, far | −8.8 | −8.9 | −9.6 | −12.1 | −15.5 | −17.3 | −22.5 | −26.7 | −34.6 | −38.3 | 17 |
| 150°, near | −7.2 | −7.1 | −6.7 | −6.1 | −6.8 | −10.7 | −14.0 | −15.7 | −24.0 | −29.1 | 0 |
| 150°, far | −9.0 | −9.1 | −9.7 | −11.4 | −12.2 | −15.4 | −20.1 | −24.6 | −32.9 | −38.5 | 13 |
| 165°, near | −7.8 | −7.7 | −7.6 | −7.3 | −7.8 | −11.3 | −17.0 | −21.8 | −32.0 | −33.3 | 0 |
| 165°, far | −9.1 | −9.1 | −9.3 | −9.7 | −10.5 | −13.8 | −17.7 | −23.3 | −33.9 | −41.0 | 6 |
| 180°, both | −8.3 | −8.3 | −8.3 | −8.4 | −8.9 | −12.2 | −16.5 | −23.0 | −33.8 | −40.7 | 0 |

Some sounds also go straight to the speakers. The two copies can reinforce
or cancel each other. With an equal copy starting at the same instant, the
far ear at 30° measures −1.8 dB between 1 and 2 kHz, below the direct copy
alone. [The test](../test_positions.py) has both sets of levels.
The second set helps fix the timing of the filter.

**How the port comes close.** [The ear filters](../ears.c) take the nearest
three-degree step. Between rows the weights and delay change in a straight
line. At rest the delay is rounded to a whole frame.

The filter counts back from the sample due at that ear, numbered zero.
Its ten groups are 0, 1, 2, 3–4, 5, 6, 7–8, 9–13, 14–19 and 20–30. Each
weight applies to the sum of its group. The mixer keeps a running total.
Subtracting two totals gives a group's sum. Where two groups meet, the
mixer multiplies the shared total just once by the difference of their weights.

The test plays noise through the mixer. For each measured row, the first
three bands must be less than 0.3 dB off, and every band through 20 kHz less
than 3 dB off, even at the quieter ear. The mean absolute error of the
row's ten bands must stay below 1 dB.
Across all three-degree steps and bands together, the total power must
stay within 0.2 dB of the reference, interpolated in dB between rows.
On six speakers the test adds the powers of both corners on each side.

As the sound moves, the weights and delays glide to their new values over
256 frames. A delay partway between samples takes a little of each. Another
move during a glide starts where the last frame left off.

**The rooms** take their sound before the ear filters, so their sends keep
their full levels.

**On six speakers** both pairs use the ear filters for the same angle.
The mixer mirrors a sound behind the listener to the front on its own side.
A sound 120° to the right uses the filters for 60° to the right. For bins 6 to 9, the
original angle determines the rear pair's share of the power. It rises in a straight line
from zero at 45° to all at 135°. The front pair takes the rest.

Inside half a meter, the mixer replaces that rear share with
`((share − 0.5) × meters + 1) / 2`. It measures horizontally, at 3.048 meters
per world unit. The gain of each pair is the square root of its share.
A footstep directly below the listener reaches both pairs at −3.0 dB each
relative to the filtered sound. At 0.49 m straight behind the listener
the rear gets −2.1 dB and the front −4.2 dB.
At exactly 0.5 m the rear takes all of it. The original library jumps there too. The center and low speakers get none of these four sends.

**Combining bins on stereo.** Both corner bins on a side carry the same
filtered samples. The mixer combines their levels as the square root of the
sum of their squares. Together they give the full filtered level. The rule holds for
mono sounds the game routes itself, including other players' voices. With a
front bin on one side, a lone rear bin on the other keeps its level.
See [the game's levels](../../../src/sound/sound_driver_channel_properties.cpp)
and [its sends](../../../src/sound/sound_stream_codecs.cpp).

**The center bin** goes to each side at 0.7071. The game has separate center
levels for stereo and surround. For a source with speaker mode `_sound_speakers_center`
(which uses the center and low-frequency bins on surround), `add_source_mixbins` in
`sound_stream_codecs.cpp` sends half the gain to each front speaker on stereo (when four
slots remain), bypassing the center bin. When the game sends another player's voice evenly to
the speakers, it gives the front pair and the center the same sound at full
level. On two speakers each side then gets 1 + 0.7071 times that level.

## Filters, oscillators and envelopes

**The low-pass** is the loop of two integrators that the game's two numbers belong
to ([their writers](../../../src/sound/sound_filter_coefficients.cpp),
[public description](https://ccrma.stanford.edu/~jos/svf/)): `band += step * (x -
low - damping * band)`, then `low += step * band`. The step is `2 * sin(pi * corner /
rate)`, written as a logarithm of 4,096 steps an octave, and the damping is the
resonance's inverse, limited to the range from `10^(−22.5 / 20)` to `2 − step`.
At 8,000 Hz the step is 1 unless the oscillator shifts it down.
With no resonance every sample then comes out as it went in. The default
cutoff for placed voices is 8,000 Hz. The game can change it with the mix
(`sound_driver_voices_and_fades.cpp`). A filter works after the resampling and before
the sends.

**The voice's peaking filter, measured on a console,** uses the same two
integrators. The step is `2^(corner / 4096)` for the signed corner word.
The damping is `q = 2^(-Q)`, where the game sets Q from 0 to 7. The output
is `x + G × q × band`, with the band **before** this sample updates either
integrator. At the center frequency, that makes `q × band` equal to the input
tone. Using the updated band advances it by one sample and spoils a deep cut.

Read the gain word as a signed 16-bit number and divide by 8,192 to get G.
This sign follows from [how the driver writes a cut](../../../src/sound/sound_driver_channels.cpp)
in `sound_filter_eq_gain_coefficient`. For a target amplitude g it writes
`g − 1` for a boost and `−(1 + g)` for a cut, to the precision of the word.
Boosts stop at 0x7fff. A cut smaller than one step gives zero.
For example, half level gives 0xd000, or −12,288. Adding −1.5 times the
tone leaves half the amplitude with the opposite sign.

A mono voice can use both filters, low-pass first. The radio uses separate
[equalizers](https://www.w3.org/TR/audio-eq-cookbook/).

**The oscillators, measured on a console,** trace triangles. Each starts at
zero after its delay, rises to the top, falls to the bottom and returns to
zero. They take 1,500 steps a second. Each unit of depth on oscillator 0 moves
the filter's corner by up to a sixteenth of an octave or the level by up to
an eighth of a decibel. On oscillator 1 it moves the pitch by up to 32 of the
4,096 pitch steps in an octave. The pitch and corner hold for a step.
The level glides in gain from the previous step's value to this one's.

**The envelope, measured on a console,** rises in a straight line. The game
counts attack and release in units of 512 samples. One chip frame lasts
32 samples. For a release setting R, chip frame zero holds the level the
voice had when the game let go, even partway through the rise. Each following
frame multiplies the target gain by `exp(−1 / (2R))` again. From frame
`11R` on, the target at frame t is `2 × (15R − t) / (2048R)` of the
starting level. Sample k, counting from zero, takes k/32 of the way
from the previous target to this one. A pause holds the oscillators
while the release continues. At `15R` the voice falls silent and the
stream returns any packets still in the queue.
With zero release the next mix returns the packets. The game's 0.1 second setting gives R = 9 and
a 90 ms release. A reset gives R = 23 and 230 ms.
For 0.2 seconds the driver truncates `0.2 × 93.75` to R = 18. After
100 ms, sample 4,800 starts chip frame 150 at the previous target,
`exp(−149 / 36)`, about −36 dB.

The game sets the [oscillators](../../../src/sound/sound_driver_channels.cpp) and
the [envelope](../../../src/sound/sound_stream_codecs.cpp). The mixer applies both
in `modulation.c`.

## Speech by radio

The scripts of ten levels play some lines by radio. The game sends them through a low-pass at 1,200 Hz to
bin 13. There one of the console's effect programs distorted the sound. The game sets
[seven values](../../../src/sound/sound_transmission_and_effects.cpp) for the effect. One sets the level.
The other six set the center frequency, gain and quality of each of two equalizers, one before the
distortion and one after it. These are floating-point settings for the effect
on bin 13. Neither gain goes through the voice filter's 16-bit conversion.
The lower the quality Q, the wider the band. Both radio equalizers use
`sin(angle) × sinh(1 / (2 Q))` for the width, where the angle is the center frequency
in radians per sample. At Q = 0.5 the factor multiplying the sine is 1.175.
A voice's own [peaking filter](#filters-oscillators-and-envelopes) uses Q to set the damping of two integrators.

For radio speech the game sets the level to 0.25 or 0.2.
It cuts 30 dB around 120 Hz before distortion and 30 dB around 80 Hz afterwards. The input that reads the
bin plays to all six speaker bins at full level.

`distortion.c` uses these numbers. What the console's program did to the wave between the two equalizers is not known.
The port makes `x / sqrt(abs(x) + 1/256)` of each sample `x`, where 1 is full scale. That gives the speech overtones
above the low-pass and leaves a line about as loud by radio as without. The 1/256 is the port's own choice. It keeps
the gain at 16 or less: without it the gain would grow without end toward silence, and the least noise in a pause
would be heard. Wherever the wave crosses zero, the curve makes a steep edge of it. That is the rasp of the line and no
click of the mixer.

## Rooms

[`sound_listener_update_environments`](../../../src/sound/sound_looping_paths.cpp) finds up to two rooms
near the first player's camera. [The driver](../../../src/sound/sound_driver_channels.cpp) sets their levels
as they fade in and out. A placed sound feeds bin 10 at the same level whichever way the listener looks.
Each room has four returns, two in front and two behind.

**What stands between.** The game gives each placed voice two losses
(`environment.c`). *Obstruction* reduces the highs on the direct path to
the speakers alone. *Occlusion* reduces the highs on both the direct path
and the path to the rooms. It reduces the lows on both paths by a quarter
as many decibels. At 48,000 samples per second the one-pole low-pass
mixes each input sample with the previous output. The proportion gives
the requested loss at 5 kHz. With the lows unchanged, a 9 dB loss there
gives 15.4 dB of loss at 12 kHz. The filter
[glides](#levels-and-the-way-to-the-speakers) to its new setting to avoid
a click when the sound comes out into the open.

**The echo** runs at 24,000 samples a second on the console. In
[reverb.c](../reverb.c) the port keeps the mixer at 48,000 and filters
the room's input at 12 kHz. Two paths of three all-pass filters each
line up at low frequencies and cancel at high frequencies. The second
path arrives one sample later. The coefficients minimize the largest
phase difference below 11.5 kHz, giving over 60 dB of attenuation above
12.5 kHz. The direct sound keeps its full bandwidth.

The game sets the delay to the first reflection, then the time from
there to the late echo. All four returns carry the first reflection
and four more at 6.7%, 10.5%, 17.4% and 24.0% of that interval. Their
levels are 0.52, 0.57, 0.54 and 0.60 times the first reflection's level.
With diffusion, four short all-pass filters spread a click into many
small returns before it reaches either part of the echo.

**The late echo** comes from eight delay lines whose ends are mixed and
fed back ([how this works](https://www.dsprelated.com/freebooks/pasp/FDN_Reverberation.html)).
Each speaker takes a different mix. The game sets the time for the level
to fall by 60 dB. At the reference frequency it multiplies that time
by a ratio. Values above 1 count as 1, so high tones fade at least as
fast as low tones. The one-pole filter on each trip through a line runs
at 24,000 samples per second. The mixer keeps separate histories for even
and odd frames, so each filter looks back two mixer frames. In a room
with 1.5 seconds of decay at low frequencies and 1.2 seconds at 5 kHz,
the [test click](../test_numbers.py) takes about 0.95 seconds to fade at 9 kHz.

A room at -64 dB or less is emptied at once. Reloading the effects empties both.

**To hear just the direct sound in a fork**, skip the call to [`sound_room_mix`](../reverb.c)
in [`sound_bus_mix`](../bus.c). Leave both calls to `render_buses` in place. That removes
the two rooms' echo while keeping the inputs that play placed sounds and radio speech.

## What the mix costs

With 25 voices in a fight, the mixer used about 9 million instructions per
picture on 64-bit ARM. This counts the work from reading the samples to
rounding the speaker sums, excluding the delay and filter at each ear.
The count assumes a new block at every change to a sound, so it can run high.
The table groups the instructions by source line. It was counted while sounds of
another rate were read along straight lines. The curve through eight samples
adds about 5 % to a busy mix on a PC.

| Part | Share |
| --- | --- |
| each sound's gains and routes, and the inputs that sounds play into (`routing.c`, `bus.c`) | 24 % |
| the packed samples (`samples.c`) | 17 % |
| adding each sound to the speakers, the inputs and the rooms (`sums.c`) | 17 % |
| sounds of another rate or pitch (now `sound_resample` in `samples.c`) | 17 % |
| the rooms' echo (`reverb.c`) | 10 % |
| what stands between (`environment.c`) | 7 % |
| filters, packets, the game's calls, the cut to 16 bits | 9 % |

With an output open, the mixer renders at most 256 frames per block.
**Every block, however short, costs each audible voice a fresh calculation
of its gains.** A call that mixes ends a block. In such a fight the game makes
some 70 calls a picture, in bursts of a few milliseconds, and more than half
ask a stream's status, set what is set already, or give a deferred position.
So the device limits which calls mix:

- One that starts, stops or feeds a sound mixes everything that is due (`sound_lock_and_mix`).
- Calls such as setting the pitch or asking for a buffer's status mix when at least
  32 frames are due or a flush is due (`sound_lock_and_mix_if_step_due`).
- A call that sets the voice volume, filter or envelope takes the lock first
  (`sound_lock_without_mixing`). Only a change calls `sound_mix_if_step_due`.
  A deferred position waits for `CommitDeferredSettings`.
- A stream's status mixes if a packet or a flush may have ended. With an
  oscillator varying the pitch of a playing packet, it always mixes
  (`may_have_ended` in `stream.c`).

**One busy second.** In [the test with 48 voices](../busy_test.c), a 10 ms
tick brings 480 frames, in blocks of 256 and 224. Blocks shorter than 32 frames
come from the work call stopping for packet callbacks and pitch steps, and
from the last few frames before a commit.
Run `python3 port/sound/test.py --only "the same samples"` and look for
`BLOCKS` in `build/port/sound/test.log` for the counts by caller.

A voice can take several reads per block. The resampler fills its input
across loop ends and reads through changes of level and cutoff while the
pitch holds and the packet lasts. That saves setting up the fractional
position again. A loop at the game's silent level needs only its cursor
until it first sounds, provided it has no filter or wall loss to remember.

The filter and envelope still take their original steps. After the last packet,
the mixer checks for a filter tail after each step. It adds the absolute
values stored in each stage of each channel and keeps the tail while any sum
exceeds a millionth of a 16-bit sample step (`filter.c`). Changing block ends can change the last
bit of a sample: in seven minutes from four levels, 18 samples of 43 million
differed, each by one such step.

**The sums.** A placed sound goes to four corners with a gain each. On two speakers all four go into one sum, and one pass
over the samples adds them. On six, the front pair and the rear pair have a sum each, and a pass adds only corners of one
pair that follow each other in the voice's list. The two sides of a frame go through a pass side by side (`add_corners` in
`routing.c`). `same_samples_test.c` holds it to the same bits as one gain after the other.
