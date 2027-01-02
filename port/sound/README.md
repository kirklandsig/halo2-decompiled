# The sound device

The game chooses recordings. The [port's mixer](#the-files) takes the place of the console's sound chip.
It mixes 48,000 frames per second, each with one signed 16-bit sample per speaker for two or six speakers.

## How it works

**A shot.** In [weapons.cpp](../../src/weapons/weapons.cpp), follow `weapon_barrel_take_shot` for a
held weapon that does not cycle through muzzle markers (`cycles_markers` is clear).
If the `_firing_effect_shot` entry names a sound, `weapon_play_effect` calls
[`sound_play_on_node`](../../src/sound/sound_play_requests.cpp) on the unit holding the weapon.
If it names an effect, [`effect_create_part`](../../src/effects/effect_instances.cpp) can play a sound.

**A scripted line.** [`hs_command_speak`](../../src/scripts/hs_game_evaluators.cpp) gives the line's name
to [`ai_dialogue_play_actor_line`](../../src/ai/speech/ai_dialogue_playback.cpp). It looks for the sound
that matches the actor's voice. [`ai_play_sound_and_wait`](../../src/scripts/ai_script_commands.cpp) asks
[`sound_impulse_slot_play_permutation`](../../src/sound/sound_impulse_playback.cpp) to play it at the unit's
head and uses the duration to set the script's wait. A placement angle puts the sound around the listener instead.

**Both sounds** reach `sound_play_from_object` and then [`sound_play_request`](../../src/sound/sound_play_requests.cpp).
[`sound_play_with_effect`](../../src/sound/sound_effect_playback.cpp) calls `sound_playback_start`.
Follow [the game's choice of recording, listener and voice](../../src/sound/README.md#how-it-works).
For either sound, [`sound_voice_update_one_shot`](../../src/sound/sound_playback.cpp) prepares
the channel and queues the first chunk of samples.
[`sound_driver_end_frame`](../../src/sound/sound_driver_channels.cpp) calls
[`sound_stream_update`](../../src/sound/sound_stream_codecs.cpp). The stream's `Process` hands a packet
to [`submit`](stream.c). [Follow that packet to the speaker samples](docs/mixing.md#one-packet).

**The mix.** One counter of output frames follows the PC's clock. With sound going to the speakers, a thread
wakes every 10 ms by default, takes the device's lock and renders the frames due. The mixer calls each playing
sound a *voice*. It plays each voice at its pitch, applies its filters and levels and sends it to the speakers
and [the two rooms](docs/mixing.md#rooms).

A call that starts, stops or feeds a sound first renders [the frames due](docs/output.md#the-devices-clock).
A change to one setting can take effect up to 0.7 ms early. Setting a voice's own volume, filter or envelope to its
present value renders nothing. Neither does a change of position that waits for `CommitDeferredSettings`
([why](docs/mixing.md#what-the-mix-costs)).

**[The queue](docs/output.md#from-the-mixer-to-the-sound-card)** covers short delays.
The mixer never waits for the sound card.

**When a packet ends.** `DirectSoundDoWork` delivers callbacks for packets already finished and those
that finish during the call. A flush or a stream release can deliver them too.
[`sound_driver_stream_callback`](../../src/sound/sound_driver_channels.cpp) returns the chunk to the codec
and can feed the stream again. It ignores packets without a chunk, including WMA packets.
See [who makes that call during a graphics wait](docs/output.md#the-devices-clock).

## The files

The [game's driver](../../src/sound/sound_driver_initialization.cpp) calls `DirectSoundCreate`.
[sound_device.h](../platform/sound_device.h) declares the calls. [device.c](device.c) opens the mixer.
[effects.c](effects.c) keeps the settings the game reads and writes. The port does the sound processor's
work in [reverb.c](reverb.c) for rooms and [distortion.c](distortion.c) for radio speech.

| Subject | Files |
| --- | --- |
| The device, its lock and its records | `device.c`, `common.c`, `state.h` |
| The game's calls on buffers, streams, the music's decoder object and the rooms | `buffer.c`, `stream.c`, `decoder.c`, `effects.c` |
| One sound: its samples, oscillators and envelope, filters, walls | `samples.c`, `bytes.h`, `lanes.h`, `modulation.c`, `filter.c`, `environment.c` |
| The distortion of speech by radio | `distortion.c` |
| Its way to the speakers, the two ears, the loops that add it there, the inputs that sounds play into, the rooms' echo | `routing.c`, `routing.h`, `ears.c`, `sums.c`, `sums.h`, `bus.c`, `reverb.c` |
| The clock, and the mix to 16 bits | `mixer.c` |
| Which output, and the wave file | `output.c`, `output.h`, `wave_file.c`, `wave_file.h` |
| The queue to the sound card, and the card's own clock | `host_output.c`, `host_output.h`, `clock_follow.c`, `clock_follow.h`, `urgent.h` |
| The systems' sound: Linux; Windows; a phone; the Mac's is in `port/macos/sound` | `pulse.c`, `pulse_server.h`, `alsa.c`, `output_linux.h`, `library_calls.h`; `output_windows.c`, `com_windows.h`; `android/aaudio.c` |
| The music | `music.c`, `music.h`, `music_linux.c`, `music_windows.c` |
| The other players' voices | `voice_source.c`, `voice_source.h` |
| The sounds kept going while the graphics driver holds the game up | `waits.c`, `waits.h`, `waits_game.cpp` |

The Linux build takes its C flags from `RUNTIME_CC` in `test_build.py`. The link takes every `.c` file here
but the tests'. `waits_game.cpp` is built like the game's own code so it can call the game's sound routine.

## What is surprising here

- **A mix that is too loud is cut flat.** Several explosions together can rasp.
  [What is known](docs/mixing.md#what-the-port-knows-and-what-it-chose) explains why the port does this.
- **[The clock thread](docs/output.md#the-devices-clock)** can keep music playing while the graphics driver makes a shader.
- **A change of the PC's speakers counts from the next start on.** The game asks for them once.
- **In a crowded fight some sounds are not heard.** That is the game's own limit, not a fault of the mixer. It has 36
  voices for mono sounds and [40 streams](../../src/sound/sound_playback.cpp) to play them on. A sound that is cut off
  fades for 0.1 s and keeps its stream until then. When the voices are in use and more than four others still fade, a
  new sound finds no stream and the game drops it.

## Build and test

From the repository's root on Linux, check the test scripts, count the game's calls or run the full
sound tests. Only the last command runs 32-bit programs.

    python3 port/sound/sound_checks_test.py
    python3 port/sound/test.py --baseline
    python3 port/sound/test.py

The first command needs only Python. The baseline needs `clang` for `i686-linux-gnu`,
`clang++` for `i686-pc-windows-msvc-elf` and `llvm-nm`. The full Linux tests also need
GNU `objcopy` and the 32-bit C library. For the Windows tests install the Windows build's
[tools](../docs/building.md) and [set up Wine](../link/docs/running.md#running-under-wine).
With the tools but no usable Wine, the Windows tests build and say `not run`.
No sound card is needed. Stand-ins for the Linux and Windows libraries can play fast or slow, stall, fail or go away.
On a full run check that all calls pass on the `calls:` line. Look for `0 failed` on the `Total` line and
check which parts say `not run`. `build/port/sound/` holds `test.log`, `summary.txt` and the wave files.

`--only WORD...` selects parts whose names contain any of the words, with capitals as shown.
For example, `--only music` tests the music. Selecting `host outputs`, even through `--only Windows`,
also runs the Linux `mixer` to make wave files. `--only` skips the individual call checks in the first row.
Check that the parts you asked for appear in the summary. A word that matches no part stops
before building and lists the part names. `--baseline` counts the game's calls without building the device.

If the test's timing thread wakes at least 30 ms late, [the test can retry](../docs/tests.md#a-check-on-a-busy-pc)
a failed clock check. Look for `run again` beside a check that passed on a later run.

| Part | What it holds the device to | Files |
| --- | --- | --- |
| startup to effects, game, sources | each call by itself, the game's own sound driver on the device, and the samples' forms | the `*_test.cpp` files in the game's own build (`samples_test.cpp` reports under `sources`) |
| mixer, processing | every sample against a second working in Python | `test_reference.py`, `mixer_test.cpp`, `processing_test.cpp`, `parameters_test.cpp`, `velocity_test.cpp` |
| host outputs | the frames arrive in order, and each one dropped, repeated or missing is counted: slow, fast, lost and late hosts, changes of devices, the delay the queue tells | `test_outputs.py`, `test_queue.py`, `test_lost_hosts.py`, `outputs_test.c`; `follow_test.c`, hours of playing on a clock of its own |
| device clock, clock edges, device order, order in a wave file | the sound goes on while the game does not call; a PC that slept; three devices in one program | `test_clock.py`, `clock_test.c`, `order_test.c`, `wave_file_test.c` |
| six speakers, speakers in wave files, host speakers | each speaker's own sound, in each system's order; what the system says it has | `test_speakers.py`, `surround_test.c` |
| positions, room sends, gliding gains, a voice taken over | each ear's delay and tone, every sample of a sound that is placed, moved or cut off, or that begins in the voice of another | `test_positions.py`, `positions_test.c` |
| gliding levels | the same for the levels the game sets itself, and for what stands between a sound and the player | `test_levels.py`, `levels_test.c` |
| the same samples | both sides at once against one at a time, loop ends, filter history, stream status and [a second with 48 voices](docs/mixing.md#what-the-mix-costs); the Windows program's samples against the Linux one's | `test_same_samples.py`, `same_samples_test.c`, `busy_test.c` |
| full scale, the rooms' echo, the game's numbers | the cut of a mix that is too loud; the echo's level, delays and decay, and what happens to a fading echo when the room changes or diffusion or the echo switches off and on; each number over the range the game uses, against what it stands for | `test_numbers.py`, `loud_test.c`, `echo_test.c`, `numbers_test.c` |
| music | the container and the decoder | `test_music.py`, `music_test.c` |
| voices, sound threads, thread priorities, the game's waits | the talkers, and their queues when the voice comes late; a stack overflow on each thread, and its priority on Windows; when the clock's thread steps in for the game | `test_threads.py`, `voice_source_test.c`, `threads_test.c`, `waits_test.c` |

The tests share `test_build.py`, `test_bench.py`, `test_windows.py`, `test_runs.py`, `checks.h`, `observe_test.c`,
`placed_voice_test.h`, `sample_filters_test.h` and `stereo_buffer_test.h`. The output stand-ins are `outputs_test_alsa.c`,
`outputs_test_pulse.c` and `outputs_test_wave.c`, with settings in `outputs_test_host.h`. The decoder stand-ins are
`music_test_linux.c` and `music_test_windows.c`, with `music_test_decoder.h`.

## Where the rest is

| Page | What it has |
| --- | --- |
| [From the mixer to the sound card](docs/output.md) | [The device's clock](docs/output.md#the-devices-clock), [Six speakers](docs/output.md#six-speakers), [What the game may rely on](docs/output.md#what-the-game-may-rely-on) |
| [How a sound is mixed](docs/mixing.md) | [What the port knows and what it chose](docs/mixing.md#what-the-port-knows-and-what-it-chose), [Samples and pitch](docs/mixing.md#samples-and-pitch), [Levels and the way to the speakers](docs/mixing.md#levels-and-the-way-to-the-speakers), [Placed sounds](docs/mixing.md#placed-sounds), [Filters, oscillators and envelopes](docs/mixing.md#filters-oscillators-and-envelopes), [Speech by radio](docs/mixing.md#speech-by-radio), [Rooms](docs/mixing.md#rooms), [What the mix costs](docs/mixing.md#what-the-mix-costs) |
| [The game's music](docs/music.md) | [music volume](docs/music.md#music-volume), the decoder on each system, Linux packages, why music may stop for a moment |
| [Voices of other players](docs/voices.md) | the five calls the voice engine makes, how a talk is kept whole |

The device's settings begin with `HALO2_PORT_SOUND_` and are in [Settings](../docs/settings.md).

## Not done

- We compared the port with the [console library in an emulator](docs/mixing.md#what-the-port-knows-and-what-it-chose)
  to check when music starts, the radio equalizers' bandwidth, the units of voice headroom
  and early reflections.
  We have no recording from a real console. The opening scene would help check clipping, the lowest tones
  and the [late echo](docs/mixing.md#rooms). Radio speech would help check [how much to distort it](docs/mixing.md#speech-by-radio).
- The outputs were tried with a real sound server and made-up speakers, six too, and the Windows output through Wine. No
  test here has had a real sound card, a wireless headset or a Windows PC.
