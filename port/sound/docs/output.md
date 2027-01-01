# From the mixer to the sound card

[`sound_output_write`](../output.c) sends the [mixer's frames](mixing.md#one-packet) to a wave file,
to the speakers or nowhere. Each frame has [two or six samples](#six-speakers).
On this page the *host* is the system's sound library with the server or card behind it.
Set `HALO2_PORT_SOUND_OUTPUT` to `off` for silence or `auto` to let the port
choose an output. With `auto`, look for `sound: auto output:` in the log.
[Settings](../../docs/settings.md) explains where to set these values.

`HALO2_PORT_SOUND_WAV` sends the mix to a wave file instead, even with
`HALO2_PORT_SOUND_OUTPUT=off`. **Choose a new file name. A new recording
overwrites an existing file.**
An app also keeps the last line that says where the sound goes in its report of the run:
which output `auto` chose, that none answers, or that a device is gone (`sound_tell_where` in
`host_output.h`). The report does not mention a wave file or an unknown output name.

**The queue.** For speakers, [`queue_write`](../host_output.c) copies the samples into a queue.
On a separate thread, `serve` sends up to 480 frames (10 ms) at a time.
It can take up to 482 from the queue for clock correction.
Follow `write_chunk` to `play_chunk`, then the output's [`play` function](../host_output.h).
The mixer never waits for the card.

On Linux `auto` tries PulseAudio ([`pulse_play`](../pulse.c)) and then ALSA ([`alsa_play`](../alsa.c)).
If the PulseAudio server does not finish connecting and answer the
speaker query within a second, the port tries ALSA. If neither opens, the port
keeps trying both if either allows a retry. Once one opens,
the port retries only that output if the device goes away.
On Windows [`wave_play`](../output_windows.c) can have ten writes outstanding.
Ten full writes give the system 100 ms of sound. On Android and the Mac, look for
`play` in [aaudio.c](../android/aaudio.c) and [coreaudio.c](../../macos/sound/coreaudio.c).

`HALO2_PORT_SOUND_QUEUE_MS` sets the queue's capacity, from 40 to 10,000 ms.
The default is 200 ms. The *lead* is half the capacity, normally 100 ms.
On opening or reopening, the thread waits until the oldest frame is that far past due.
It does so again after waiting for frames more than 10 ms beyond the host's reserve.
A 40 ms queue gives a 20 ms lead, but covers shorter delays. The device can add a delay of its own.

On overflow the mixer drops the oldest frames and keeps the newest half
of the queue. A card can also stop long enough to fall behind without
filling the queue. After an overflow or a write that took at least 20 ms
and a fifth of the lead, `catch_up` checks ten times, once every 20 writes. It subtracts the most the host held
from the lead, down to zero. If the lowest queue level exceeds that by more than a quarter of the lead,
the thread drops the excess. Smaller delays can remain. When another device opens,
the thread keeps at most the usual lead. The system's library is asked to hold 100 ms of sound itself, since
nothing in the queue can help while the thread that feeds it is held up.

At the end of a run one line gives the dry spells and the
frames that gave way, if any (`sound: NAME output: N underruns, M frames dropped`).

**How far behind.** `sound_output_behind` estimates playback delay in frames. It averages the queue,
the age of the newest frame and the host's count (or its reserve) over about half a second.
On Windows the playback position can show a delay even after the driver has returned the blocks.
After each write `pulse.c` asks the PulseAudio server for
the delay unless it still awaits an answer. The client library's estimate between
answers can wander by tens of milliseconds. A film's
pictures follow [that count](../../library/docs/movies.md). A headset may add a delay the driver
cannot report. Other pictures keep their own pace.

**The card's own clock** (`clock_follow.c`) runs a little fast or slow beside the PC's. How much
sound waits in the queue and in the device shows it, and the thread leaves out or repeats single
frames, two in 10 ms at most, spread evenly. `follow_test.c` checks an hour of play with the card's
clock 3,000 parts per million fast or slow. Correction starts after two successive averages miss the target on the
same side by more than 10 ms or a quarter of the lead, whichever is greater. A sudden change
mostly in the host's delay can shift the target instead.

## Testing for gaps

Set `HALO2_PORT_SOUND_FOLLOW=0` in the environment to try without
clock correction. Restore it before trying `HALO2_PORT_SOUND_TICK_MS=0`, which stops
the mixer's periodic wakeups.

## A host that fails

The queue's thread makes the calls into the system's sound library.

- [`sound_host_call`](../host_output.c) normally waits up to five seconds at startup.
  If the host has already started the output, it waits for the call to return.
  Otherwise the game can start in silence and play sound when the host answers.
- With no sound card, with one that another program has to itself, or after a write
  that fails (a headset pulled out, a server started again), the queue looks for one
  every second. The mixer goes on, so the sound comes back where the game is by then.
  The log announces the first loss and return. The final count includes later stops.
- Windows gives a block two seconds to come back. PulseAudio gets two seconds
  to make room for a write even if the server keeps sending other events.
  It also gets two seconds to acknowledge the final drain. These limits cover
  the port's waits. A call inside the library can itself take longer.
- If no output opens or allows a retry, `auto` logs `sound: auto output: silence`.
  A missing library rules out its output. ALSA also needs the component for its
  default device (a 32-bit part for a 32-bit build).
- At shutdown `queue_close` allows the queue and the host's reserve plus three seconds.
  It skips the wait if the host has yet to answer. It leaves behind a thread still in the library.

The thread stays when an output closes: a program that ends as one of its threads
does can fault. On Windows the library stays loaded too, by the runtime's one loader
(`port/runtime/host_wave.h`). The Linux libraries go with their device, so a card
plugged in later is seen. The Android output (`android/aaudio.c`) waits up to two
seconds per write attempt, since a wireless headset can take long until it plays,
and counts the way to the headset into its delay.

**The wave file** is written as the mixer goes, its header kept true, so a run that
is stopped leaves a file that plays. If the game makes the device again in the
same run, recording continues if the file reopens with the same path (under
1,024 bytes) and channel count. The file stops growing at the format's 4 GB limit.

## Checking a change of devices

The game goes on when the speakers go away. In the queue test, sound returns within one retry
plus the lead. A second after the device returns, the queue and host together hold at most
the lead plus a quarter of it and one write. No frame repeats in this test. A driver that is stuck
holds up the end of the game only for the time allowed above.

[The queue test](../host_output_test.c) starts the writer with working
speakers or an unanswered open. Each step lets one write or retry proceed,
interrupts it, or quits. Stopping just the card leaves the mixer running.
Sleeping stops both. The test numbers the frames, counts the log lines and
checks the time to retry and quit.

[The output test](../outputs_search_test.c) sends numbered six-channel
sound through ALSA, PulseAudio, Windows and optionally Android with stand-in libraries. Steps include a new
speaker layout, a failed write, a driver that stops playing and a close.
The Android test also tries a stream that answers 44,100 Hz to a request
for 48,000. The output closes that stream and tries stereo at 48,000 Hz.

Run the commands at the tops of those files on 64-bit Linux. The second
lists the extra compiler flags for Android. Both try the shortest orders
first through six steps, extending each state once. Each trial ends with
working speakers and fresh sound unless it already quit. A failure prints
the steps that led to it.

## The device's clock

One counter of output frames follows the PC's steady clock. Starting, stopping,
feeding, pausing or resuming a sound first renders everything due before the
change. Some settings, such as pitch, can take effect less than 32 frames
(0.7 ms) early. [What the mix costs](mixing.md#what-the-mix-costs) explains
which calls render and when.

The console's hardware played on between the game's calls. Here, while a host
output plays, a thread takes the device's lock every 10 ms by default and renders
what is due. The thread leaves packet callbacks for `DirectSoundDoWork`, which the
game normally calls at the start of each frame. With a wave file, no output or
`HALO2_PORT_SOUND_TICK_MS=0`, the game's calls do all the mixing.

A stopped program can resume with the clock far ahead. On Windows the clock
also counts system sleep. With the clock thread running, a gap over two seconds is
skipped in full. Each sound resumes where it was. Without the thread one call
renders a minute at most.

The device opens its output when the game makes it and normally drains the queue
on release or exit. A closing app sends silence. Android closes without waiting for playback.
Once started, the clock and queue threads stay alive between devices. For a stack overflow report, Linux
gives each an alternate signal stack and Windows reserves room on its own stack.

On Windows `urgent.h` asks for a higher priority for both threads, highest
for the one that feeds the card. Otherwise a busy processor can keep them
waiting while the card runs out of sound. On Linux the port leaves their
priorities alone.

**While the graphics driver holds the game up.** The game hands on its music, its
speech and its longer effects piece by piece, once a picture. It can queue
[two packets of music](music.md). The driver can take seconds to make a shader
for the first time, long enough to play both packets.

The graphics code marks the wait with `port_stop_begin` and `port_stop_end`.
After the clock thread has counted 60 ms of the same wait, it calls
`sound_system_update_while_waiting`, the game's own routine for keeping sound
going during a load. This routine can call `DirectSoundDoWork` on the clock
thread. The game's thread waits for the routine to finish before going on.

During a campaign cutscene `waits_game.cpp` skips the update. The sound already
handed over plays out, then the words wait for the picture. On the Mac the
clock thread mixes the queued sound but cannot yet call the game's update
routine during a graphics wait.

## Six speakers

With `HALO2_PORT_SOUND_CHANNELS` unset or set to `auto`, the Linux, Windows
and Mac outputs normally ask about the default device. ALSA uses `HALO2_PORT_SOUND_ALSA_DEVICE`
if set. A device that opens at startup and reports six speakers gets six channels.
Otherwise the mixer uses two, even if a device opens later. Android and
wave files default to two. Set `HALO2_PORT_SOUND_CHANNELS=2` or
`HALO2_PORT_SOUND_CHANNELS=6` to choose for yourself. A value of `1` gives a warning
and stereo. See [how to try mono in a fork](mixing.md#one-packet). Restart the game after
a change. The game asks for the speaker count when it creates the sound
device. Plugging in another output during play leaves that count unchanged.
With automatic detection, look for `the host has six speakers, using 6 channels`
in the log. The port does not announce a choice of two.

ALSA can report six channels even when only two speakers are plugged in.
Use `HALO2_PORT_SOUND_CHANNELS=2` in that case. Where ALSA's default device
hands the sound to a sound server, it cannot say how many speakers there are,
and the port plays two channels. Use `HALO2_PORT_SOUND_CHANNELS=6` for six.

ALSA's usual device takes six channels for a device of two and plays the front
pair alone. So with six channels the port first asks the device how many it has
itself. It asks again when it reopens after a loss. For one with fewer
than six it mixes the six down to two. If a device
refuses six channels, ALSA, Windows and Android try two. The first time one of these
plays the six as two, the log says `the device takes no six channels, playing them as two`.
Each front channel gets the center and its own rear channel at 181/256 of
their level and the low frequency channel at half level. PulseAudio and
the Mac's sound do their own mixing.

If you plug headphones in during six-speaker play, the mixer still uses
the [six-speaker ear filters](mixing.md#placed-sounds). When the port folds
the six channels into two, a sound directly behind you beyond half a meter
has the tone of one ahead and plays about 3 dB quieter. Restart with the
headphones selected for stereo placement.

The order in a frame is front left, front right, center, low frequency, rear left,
rear right; an output puts it into the system's order. The low frequency channel
gets the whole band, and a receiver keeps what it plays of it.

## What the game may rely on

- `DirectSoundCreate` returns the same device each time and counts the references.
  The last release frees the streams, buffers and effects.
- The buffer's flags say whether it takes input from streams or effects. Stopping
  a buffer keeps its place, pausing freezes it, and a place past the end is the end.
- The game's sound driver asks for two packets per stream. The film player asks
  for 128. If supplied, the status word reads `0x8000000a` until an accepted packet finishes.
  On success the device writes the byte count and then status 0 where requested.
  [ADPCM packets](../../../src/sound/sound_stream_codecs.cpp) leave both fields null. A callback can
  supply another packet at the same output frame without a gap. A later refill
  after the stream runs dry starts a fresh sound.
- `Flush` first renders what is due, then returns the remaining packets as failed
  with the count of bytes played. It delivers all pending callbacks before returning.
  `FlushEx` can let the envelope fall first and leave the callbacks for a later work call.
- `CommitDeferredSettings` applies deferred listener and source changes together.
  `XAudioSetEffectData` updates a room as soon as it is called.
- The campaign's pause screen requests a 0.25 s fade for streams that allow a pause.
  On resume the game requests a 0.1 s rise. [`sound_stream_set_envelope`](../../../src/sound/sound_stream_codecs.cpp)
  rounds both down to whole [envelope steps](mixing.md#filters-oscillators-and-envelopes).
  The fade takes 23 steps (230 ms) and the rise takes 9 (96 ms).
  A sound's class can let it play through a pause.
- [`sound_voice_restart_stream`](../../../src/sound/sound_playback.cpp) works out
  the byte in the current chunk at which a sound goes on. ADPCM starts a little
  earlier if fewer than 72 bytes would be left, and at the beginning of a chunk
  shorter than that. WMA ignores the offset.

**Less common buffer calls.** `buffer_test.cpp` checks locking a buffer's samples,
setting its playback position, asking whether it is playing, stopping it and
changing the levels of its bins. The game's impulse effects use the first two
calls to play a curve as a sound.
