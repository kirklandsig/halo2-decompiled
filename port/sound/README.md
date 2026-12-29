# The sound device

[The game](../../src/sound/README.md#how-it-works) chooses recordings and reads their chunks.
[`sound_stream_update`](../../src/sound/sound_stream_codecs.cpp) calls `Process` to send a packet to [`submit`](stream.c).
The port mixes 48,000 frames per second, each with one 16-bit sample per speaker for two or six speakers.

## How it works

**The mix.** One counter of output frames follows the PC's clock. With sound going to the speakers, a thread
wakes every 10 ms by default, takes the device's lock and renders the frames due. The mixer calls each playing
sound a *voice*. It plays each voice at its pitch, applies its filters and levels and sends it to the speakers
and [the two rooms](docs/mixing.md#rooms).

A call that starts, stops or feeds a sound first renders [the frames due](docs/output.md#the-devices-clock).
A change to one setting can take effect up to 0.7 ms early. Setting a volume, filter or envelope to its present
value renders nothing. Neither does a change of position that waits for `CommitDeferredSettings`
([why](docs/mixing.md#what-the-mix-costs)).

**The queue.** The mixer never waits for the sound card. Its frames go into a queue, and one thread hands them to the
system's sound library in pieces of up to 10 ms. By default the card plays about 0.1 s behind the mixer.
[From the mixer to the sound card](docs/output.md) explains how the queue covers short delays and what
happens when it fills or runs dry.

**When a packet ends.** The mixer records its completion. The game's next call to `DirectSoundDoWork` normally
delivers the callback. [The device's clock](docs/output.md#the-devices-clock) explains who makes that call
while the game waits for the graphics driver.

## The files

| Subject | Files |
| --- | --- |
| The device, its lock and its records | `device.c`, `common.c`, `state.h` |
| The game's calls on buffers, streams, the music's decoder object and the rooms | `buffer.c`, `stream.c`, `decoder.c`, `effects.c` |
| One sound: its samples, oscillators and envelope, filters, walls | `samples.c`, `bytes.h`, `modulation.c`, `filter.c`, `environment.c` |
| The distortion of speech by radio | `distortion.c` |
| Its way to the speakers, the loops that add it there, the inputs that sounds play into, the rooms' echo | `routing.c`, `routing.h`, `sums.c`, `sums.h`, `bus.c`, `reverb.c` |
| The clock, and the mix to 16 bits | `mixer.c` |
| Which output, and the wave file | `output.c`, `output.h`, `wave_file.c`, `wave_file.h` |
| The queue to the sound card, and the card's own clock | `host_output.c`, `host_output.h`, `clock_follow.c`, `clock_follow.h`, `urgent.h` |
| The systems' sound: Linux; Windows; a phone; the Mac's is in `port/macos/sound` | `pulse.c`, `pulse_server.h`, `alsa.c`, `output_linux.h`; `output_windows.c`, `com_windows.h`; `android/aaudio.c` |
| The music | `music.c`, `music.h`, `music_linux.c`, `music_windows.c` |
| The other players' voices | `voice_source.c`, `voice_source.h` |
| The sounds kept going while the graphics driver holds the game up | `waits.c`, `waits.h`, `waits_game.cpp` |

The Linux build takes its C flags from `RUNTIME_CC` in `test_build.py`. The link takes every `.c` file here
but the tests'. `waits_game.cpp` is built like the game's own code so it can call the game's sound routine.

## What is surprising here

- **A mix that is too loud is cut flat.** You may hear a rasp where several explosions come together.
  [What is known](docs/mixing.md#what-the-port-knows-and-what-it-chose) explains why the port does this.
- **The clock thread can keep music playing while the graphics driver makes a shader.** After 60 ms of the
  same wait it calls the game's own sound routine. It skips this call during campaign cutscenes. The Mac build
  leaves it out altogether ([how](docs/output.md#the-devices-clock)).
- **A change of the PC's speakers counts from the next start on.** The game asks for them once.

## Build and test

From the repository's root on Linux:

    python3 port/sound/test.py

The Linux tests need `clang` for `i686-linux-gnu`, `clang++` for `i686-pc-windows-msvc-elf`, `llvm-nm`,
GNU `objcopy` and the 32-bit C library. For the Windows tests install the Windows build's
[tools](../docs/building.md) and [set up Wine](../link/docs/running.md#running-under-wine).
With the tools but no usable Wine, the Windows tests build and say `not run`.
No sound card is needed. Stand-ins for the Linux and Windows libraries can play fast or slow, stall, fail or go away.
On a full run check that all calls pass on the `calls:` line. Look for `0 failed` on the `Total` line and
check which parts say `not run`. `build/port/sound/` holds `test.log`, `summary.txt` and the wave files.

`--only WORD...` selects parts whose names contain any of the words, with capitals as shown. For example, `--only music`
tests the music and `--only Windows` the Windows parts. `--only` skips the individual call checks in the
first row below. Check that the parts you asked for appear in the summary. A word that matches nothing
gives `0 checks passed, 0 failed`. Selecting `host outputs` also runs `mixer` to make the wave files the
outputs use. `--baseline` counts the game's calls without building the device.

Five parts depend on the PC's clock. They are `host outputs`, `device clock`, `device order`, `six speakers`
and `host speakers`. If one fails and a thread woke up at least 30 ms late, the test repeats that part alone,
up to five runs in all. A line with `run again` names each check that passed on a later run.

| Part | What it holds the device to | Files |
| --- | --- | --- |
| startup to effects, game, sources | each call by itself, the game's own sound driver on the device, and the samples' forms | the `*_test.cpp` files in the game's own build (`samples_test.cpp` reports under `sources`) |
| mixer, processing | every sample against a second working in Python | `test_reference.py`, `mixer_test.cpp`, `processing_test.cpp` |
| host outputs | the frames arrive in order, and each one dropped, repeated or missing is counted: slow, fast, lost and late hosts, changes of devices, the delay the queue tells | `test_outputs.py`, `test_queue.py`, `test_lost_hosts.py`, `outputs_test.c`; `follow_test.c`, hours of playing on a clock of its own |
| device clock, clock edges, device order, order in a wave file | the sound goes on while the game does not call; a PC that slept; three devices in one program | `test_clock.py`, `clock_test.c`, `order_test.c`, `wave_file_test.c` |
| six speakers, speakers in wave files, host speakers | each speaker's own sound, in each system's order; what the system says it has | `test_speakers.py`, `surround_test.c` |
| positions, room sends, gliding gains, a voice taken over | every sample of a sound that is placed, moved or cut off, or that begins in the voice of another | `test_positions.py`, `positions_test.c` |
| gliding levels | the same for the levels the game sets itself, and for what stands between a sound and the player | `test_levels.py`, `levels_test.c` |
| the same samples | the loops that add both sides of a frame at once against plain ones, to the last bit; calls that change nothing mix nothing, and a stream's status is right all the same | `test_same_samples.py`, `same_samples_test.c` |
| full scale, the rooms' echo, the game's numbers | the cut of a mix that is too loud; the echo's level, delays and decay, and no copy that stands out; each number over the range the game uses, against what it stands for | `test_numbers.py`, `loud_test.c`, `echo_test.c`, `numbers_test.c` |
| music | the container and the decoder | `test_music.py`, `music_test.c` |
| voices, sound threads, thread priorities, the game's waits | the talkers, and their queues when the voice comes late; a stack overflow on each thread, and its priority on Windows; when the clock's thread steps in for the game | `test_threads.py`, `voice_source_test.c`, `threads_test.c`, `waits_test.c` |

What the parts share: `test_build.py`, `test_bench.py`, `test_windows.py`, `test_runs.py`, `checks.h` and
`observe_test.c`. The stand-ins are `outputs_test_alsa.c`, `outputs_test_pulse.c` and `outputs_test_wave.c` for the
outputs, with their settings in `outputs_test_host.h`, and `music_test_linux.c` and `music_test_windows.c` for the
music's decoder.

## Where the rest is

| Page | What it has |
| --- | --- |
| [From the mixer to the sound card](docs/output.md) | [The device's clock](docs/output.md#the-devices-clock), [Six speakers](docs/output.md#six-speakers), [What the game may rely on](docs/output.md#what-the-game-may-rely-on) |
| [How a sound is mixed](docs/mixing.md) | [What the port knows and what it chose](docs/mixing.md#what-the-port-knows-and-what-it-chose), [Samples and pitch](docs/mixing.md#samples-and-pitch), [Levels and the way to the speakers](docs/mixing.md#levels-and-the-way-to-the-speakers), [Placed sounds](docs/mixing.md#placed-sounds), [Filters, oscillators and envelopes](docs/mixing.md#filters-oscillators-and-envelopes), [Speech by radio](docs/mixing.md#speech-by-radio), [Rooms](docs/mixing.md#rooms), [What the mix costs](docs/mixing.md#what-the-mix-costs) |
| [The game's music](docs/music.md) | the decoder on each system, the packages of each Linux release, why music may stop for a moment |
| [Voices of other players](docs/voices.md) | the five calls the voice engine makes, how a talk is kept whole |

The device's settings begin with `HALO2_PORT_SOUND_` and are in [Settings](../docs/settings.md).

## Not done

- Nobody has compared the port with a console, by ear or by a recording. A recording of the opening scene from a console
  would settle the cut at full scale, the lowest tones, the rooms, the rear speakers and what two speakers get of them.
  A recording of speech by radio would settle [how much to distort it](docs/mixing.md#speech-by-radio).
  The port supplies [its own echo](docs/mixing.md#rooms).
- The outputs were tried with a real sound server and made-up speakers, six too, and the Windows output through Wine. No
  test here has had a real sound card, a wireless headset or a Windows PC.
