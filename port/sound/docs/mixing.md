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

The mixer writes the result when a packet ends. The next `DirectSoundDoWork` delivers
the callbacks in order. Even a cached ADPCM chunk too short for a single sample takes
its turn in the queue. Its callback lets the game unlock the chunk and move on.
Refusing the packet would make the game try the same chunk again on each update.

[`sound_stream_flush`](../../../src/sound/sound_stream_flush.cpp) resumes a held stream
before starting its fade. A packet that finishes during the fade succeeds. At the end of
the fade the mixer returns the rest as failed. When a level ends, the driver halts every
channel. The synchronous flush delivers even the pending callbacks before the driver
releases the remaining chunks.

For a menu pause, [the game](../../../src/sound/sound_playback.cpp) leaves classes marked
`plays_through_pause` running. It pauses the two looping impulse buffers at their cursors.
For other voices it resets the stream and keeps the chunks for the restart. ADPCM resumes
at the byte offset the game calculates. The [music decoder](music.md) ignores that offset.

## What the port knows and what it chose

The mixer calls one playing sound a *voice*. A *bin* is a numbered destination
for sound. A *send* gives a bin and the level at which a voice feeds it.
A *room* adds the echoes of the player's surroundings. A *return* carries
the echo back to a speaker. An *input buffer* mixes the sounds sent to it
and sends the result on through its own bins.

Replaying the game's calls through the console library in an emulator
gave the music's starting point, the radio equalizers' bandwidth, the
early reflections, clipping at full scale, the units of voice headroom,
[how a placed sound reaches each ear](#placed-sounds) and
[how walls and the echo affect high tones](#rooms). The port uses its
own short filters to come close to those measurements. A recording from
the console's speakers would still help check the final mix.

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

It is not known what the console's analog output did with the lowest tones, nor
whether it cut a bin before the bins were added up. The port cuts once, at the end.

With the same calls from ten minutes of heavy fighting, 110,000 to 139,000 samples
at the two front speakers reached full scale in the original mixer and 84,000 to
113,000 in the port's mixer. Up to that point the port left at least as much
headroom as the original. What the last program on the console's sound processor
does with the sum is not known.

**The port's own choices,** where neither the game nor a public description says
what the hardware did:

- how much of the center and a room's rear returns each speaker gets;
- that a level the game moves glides to its new value, and for how long;
- how a room spreads a click in time and builds the late echo from delay lines;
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
| 0 or 6, 1 or 7: front left, front right | that side, 1; for a sound that has a rear bin too, see [Placed sounds](#placed-sounds) |
| 2: center | 0.7071 to each side |
| 3: low frequency | 1/2 to each side |
| 4 or 8, 5 or 9: rear left, rear right | that side, 0.7071; for a sound that has a front bin too, see [Placed sounds](#placed-sounds) |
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
gives them as levels and pitches. At startup the game calls `DirectSoundUseLightHRTF4Channel`.
Sounds without a place keep their own speaker levels and skip the ear filters.

**Direction.** [The mixer](../routing.c) measures how far the sound lies to the
listener's right and how far ahead. These two distances give the angle. A sound
to your right is still at 90° if it rises above you. A sound directly overhead,
underfoot or at your position uses the angle straight ahead. The full distance,
including height, still counts for the level.

**On two or six speakers** each ear gets the full level after distance loss,
then its own delay and filter. A sound to your right reaches your right ear
first. At 90° the left ear hears it 30 frames later, about 0.6 ms. The right
ear hears much less bass, but more of the high tones. Straight ahead or
directly behind, both ears hear the same thing.

**What the original library played.** Each number in the eight bands is
the change in dB from the same noise without a place. The headings give
the upper edge in Hz, starting at 40 Hz. The delay is in frames at 48 kHz.

| Angle, ear | 125 | 250 | 500 | 1,000 | 2,000 | 4,000 | 8,000 | 12,000 | Delay |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0°, both | +1.2 | +1.0 | +0.5 | −1.5 | −1.9 | −2.5 | −4.5 | −1.9 | 0 |
| 15°, near | −1.2 | −1.5 | −2.1 | −3.8 | −2.6 | −2.5 | −3.6 | −2.4 | 0 |
| 15°, far | +4.8 | +4.6 | +4.1 | +1.9 | +1.1 | −1.2 | −5.5 | −2.7 | 4 |
| 30°, near | −1.8 | −1.6 | −1.3 | −0.6 | −1.2 | −0.8 | −0.8 | −2.9 | 0 |
| 30°, far | +6.9 | +6.7 | +6.0 | +2.9 | +1.7 | −0.8 | −7.1 | −5.5 | 12 |
| 45°, near | −1.8 | −1.6 | −0.9 | +1.2 | +2.3 | +0.9 | −0.7 | −1.2 | 0 |
| 45°, far | +8.4 | +8.2 | +7.6 | +4.4 | −0.9 | −1.8 | −8.1 | −10.6 | 18 |
| 60°, near | −4.4 | −3.8 | −2.3 | +0.5 | +0.9 | −1.0 | −0.5 | +0.5 | 0 |
| 60°, far | +8.5 | +8.3 | +8.1 | +6.5 | +0.9 | −4.4 | −10.3 | −13.8 | 22 |
| 75°, near | −3.7 | −3.1 | −1.7 | +0.9 | +0.5 | −6.9 | +0.5 | +1.1 | 0 |
| 75°, far | +7.5 | +7.5 | +7.4 | +6.9 | +4.5 | −6.0 | −12.9 | −17.0 | 28 |
| 90°, near | −15.3 | −10.8 | −6.3 | −1.3 | −0.6 | −11.7 | +0.7 | +1.0 | 0 |
| 90°, far | +6.5 | +6.5 | +6.5 | +6.2 | +4.7 | −2.7 | −10.7 | −12.3 | 30 |
| 105°, near | −8.0 | −6.3 | −3.5 | +0.6 | +1.4 | −7.9 | +1.4 | +1.4 | 0 |
| 105°, far | +7.4 | +7.3 | +7.3 | +6.8 | +4.3 | −6.2 | −11.5 | −14.9 | 27 |
| 120°, near | −5.0 | −4.1 | −2.3 | +1.1 | +1.8 | −6.6 | +3.1 | +1.7 | 0 |
| 120°, far | +8.4 | +8.3 | +8.0 | +6.3 | +0.3 | −4.7 | −10.1 | −11.8 | 22 |
| 135°, near | +0.7 | +1.2 | +2.2 | +4.3 | +3.9 | −2.1 | +2.6 | +0.4 | 0 |
| 135°, far | +7.9 | +7.7 | +7.1 | +4.0 | −0.3 | −1.9 | −7.4 | −12.2 | 17 |
| 150°, near | +4.3 | +4.6 | +5.2 | +6.4 | +5.7 | +1.1 | −1.1 | −3.8 | 0 |
| 150°, far | +6.4 | +6.2 | +5.7 | +3.8 | +2.7 | −1.6 | −6.7 | −11.3 | 13 |
| 165°, near | +5.2 | +5.2 | +5.4 | +5.8 | +5.3 | +0.2 | −5.3 | −9.9 | 0 |
| 165°, far | +5.4 | +5.3 | +5.2 | +4.6 | +3.7 | −1.2 | −5.5 | −10.9 | 6 |
| 180°, both | +5.2 | +5.2 | +5.2 | +5.2 | +4.6 | −0.5 | −5.7 | −12.1 | 0 |

Some sounds also go straight to the speakers. The two copies can reinforce
or cancel each other. For example, at 30° the far ear gains 1.7 dB between
1 and 2 kHz with the placed sound alone, but loses 3.4 dB with both copies.
[The test](../test_positions.py) gives the measurements for both cases.

**How the port comes close.** [The ear filters](../ears.c) take the nearest
three-degree step. Between rows the weights and delay change in a straight
line. At rest the delay is rounded to a whole frame. The fit uses slightly
different delays at 30°, 60°, 75°, 105°, 120° and 135° (11, 24, 29, 28, 23 and 18 frames)
to match the tone when both copies play.

Count back from the sample due at that ear. The first four samples each
have their own weight. The remaining weights apply to the sums of samples
4–5, 6–7, 8–10, 11–14, 15–20 and 21–30. The mixer keeps a running total.
Subtracting two totals gives a group's sum. Where two groups meet, the
mixer multiplies the shared total just once by the difference of their weights.

The test plays noise through the mixer and checks each measured row up to
12 kHz. The mean absolute error must stay within 1 dB and each band within
4 dB. Across all three-degree steps and bands together, the total power must
stay within 0.2 dB of the reference, interpolated in dB between rows.
On six speakers the test adds the powers of both corners on each side.

**Above 12 kHz** the fit is less close. Calculated from the weights, the
mean absolute errors for the placed sound alone are 1.0 dB at 12–16 kHz
and 1.4 dB at 16–20 kHz. At 150° the near ear gets 4.9 dB too much in the
higher band. With both copies the means are 1.2 and 0.5 dB. The largest
difference is at 15°, where the near ear gets 6.7 dB too little at 12–16 kHz.
The measured powers alone cannot tell us the original waveform.

As the sound moves, the weights and delays glide to their new values over
256 frames. A delay partway between samples takes a little of each. Another
move during a glide starts where the last frame left off. The room still
hears the whole sound before it reaches the ears.

**On six speakers** both pairs use the ear filters for the same angle.
Mirror a sound behind you to the front on its own side. A sound 120° to
your right uses the filters for 60° to the right. The original angle
determines the rear pair's share of the power. It rises in a straight line
from zero at 45° to all at 135°. The front pair takes the rest.

Inside half a meter, replace that rear share with
`((share − 0.5) × meters + 1) / 2`. Measure horizontally, at 3.048 meters
per world unit. The gain of each pair is the square root of its share.
A footstep directly below you reaches both pairs at −3.0 dB each. At
0.49 m straight behind you the rear gets −2.1 dB and the front −4.2 dB.
At exactly 0.5 m the rear takes all of it. The jump is in the console
measurements. The center and low speakers get none of these four sends.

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
bin 13. There one of the console's effect programs distorted the sound. The game sets
[seven values](../../../src/sound/sound_transmission_and_effects.cpp) for the effect. One sets the level.
The other six set the center frequency, gain and quality of each of two equalizers, one before the
distortion and one after it.
The lower the quality Q, the wider the band. Both radio equalizers use
`sin(angle) × sinh(1 / (2 Q))` for the width, where the angle is the center frequency
in radians per sample. At Q = 0.5 the factor multiplying the sine is 1.175.
A voice's own peaking filter uses `sin(angle) / (2 Q)`.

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
The table groups the instructions by source line.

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
**Every block, however short, costs each audible voice a fresh calculation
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

**One busy second.** In [the test with 48 voices](../busy_test.c), a 10 ms
tick brings 480 frames, in blocks of 256 and 224. Of 388 device blocks, 111
are shorter than 32 frames. They come from the work call stopping for packet
callbacks and pitch steps, and from the last few frames before a commit.
Run `python3 port/sound/test.py --only "the same samples"` and look for
`BLOCKS` in `build/port/sound/test.log` for the counts by caller.

A voice can take several reads per block. The resampler fills its input
across loop ends and reads through changes of level and cutoff while the
pitch holds and the packet lasts. That saves setting up the fractional
position again. A loop at the game's silent level needs only its cursor
until it first sounds, provided it has no filter or wall loss to remember.

The filter and envelope still take their original steps. The mixer checks
each stage of each channel at the end of a block. It adds the absolute values
stored in each stage and stops the filter when no sum exceeds a millionth
of a 16-bit sample step (`filter.c`). Changing block ends can change the last
bit of a sample: in seven minutes from four levels, 18 samples of 43 million
differed, each by one such step.

**The sums.** A placed sound goes to four corners with a gain each. On two speakers all four go into one sum, and one pass
over the samples adds them. On six, the front pair and the rear pair have a sum each, and a pass adds only corners of one
pair that follow each other in the voice's list. The two sides of a frame go through a pass side by side (`add_corners` in
`routing.c`). `same_samples_test.c` holds it to the same bits as one gain after the other.
