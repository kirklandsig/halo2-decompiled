<!-- Building the native sound device and interpreting its rendered samples. -->

# Native sound device

The device mixes the game's buffers and stream packets into 48,000 Hz, stereo, signed 16-bit PCM. The default output is silent. Playback, cursor updates and packet callbacks use the same host clock with every output.

| Setting at device creation | Output |
| --- | --- |
| Both switches unset or empty | Silent playback with no audio file or host connection. |
| `HALO2_PORT_SOUND_WAV` names a file | Create or truncate that file and write little-endian PCM with a 44-byte RIFF/WAVE header. The path takes precedence over the host switch. |
| `HALO2_PORT_SOUND_OUTPUT=pulse` | Load the 32-bit PulseAudio simple library at run time and play stereo PCM through the default host device. An unavailable library or connection gives one message and playback continues silently. |

The last device release renders the outstanding interval and finalizes the wave sizes. Normal process exit also finalizes frames already written. Classic RIFF limits the file to the largest whole stereo frame whose lengths fit its 32-bit fields. A write failure or the size limit closes the output and leaves the playback clock running.

## Sources and clock

PCM reads unsigned bytes around 128, or little-endian signed 16-bit words. Stereo uses interleaved left and right samples. The 1,000 Hz impulse in `function_221490` is mono 8-bit PCM. The decoded-music channel in `function_21e410` uses 44,100 Hz stereo 16-bit PCM. [Impulse creation](../../src/unknown_221490.cpp) and [channel formats](../../src/unknown_21e330.cpp).

For the 4-bit format, `function_21e410` specifies **64 frames in 36 bytes per channel**. Each channel has a four-byte header with a signed little-endian predictor, a step index and a reserved byte. All channel headers precede the payload. Each group then has four bytes for the left channel followed, in stereo, by four for the right. Nibbles run low first. The predictor supplies frame zero. The next 63 nibbles update it, saturating to 16 bits and keeping the step index in 0 through 88. The last high nibble is padding. The next block supplies a fresh predictor and index. A truncated final block renders only the frames present for all its channels. [Game block dimensions](../../src/unknown_21e330.cpp), [public IMA quantizer, section 6.2](https://www.cs.columbia.edu/~hgs/audio/dvi/IMA_ADPCM.pdf#page=31), and [public block-framing reference](https://ffmpeg.org/pipermail/ffmpeg-cvslog/2024-December/146567.html).

The monotonic clock advances one shared output-frame counter. Control changes first render the whole frames already due under the old settings. Fractional clock time carries across calls. Each voice advances at its stated sample rate times `2^(pitch / 4096)`. The stream updater bounds pitch to -32767 through 8191. The mixer represents the resulting rate to the nearest 1/4096 Hz. Integer sample rates, including 44,100 Hz, advance exactly. Linear interpolation crosses loop and queued-packet boundaries. A one-shot holds its last sample until its end. The silent output advances the same phase and boundaries without reading sample data. [Pitch conversion](../../src/unknown_21e330.cpp) and [driver pitch limits](../../src/unknown_21fa80.cpp).

The decoder object's compressed music stays silent this round. Its in-memory input callback and finite 64 KiB output packets keep their existing behavior. A short final read produces a padded silence packet, then the next request completes with zero bytes.

## Gain and stereo routing

The game converts amplitude to hundredths of a decibel using `2000 * log10(gain)`. It maps zero gain to -6400, labels -64 dB routes muted and sets an unused impulse to -10000. Each voice and each send therefore uses digital silence at or below -6400, unity at or above zero, and `10^(volume / 2000)` in between. Each headroom step halves amplitude. This bit interpretation is a port choice. The game sets voice headroom to zero and `function_21f490` bounds bin headroom to 0 through 7. The mixer applies voice and per-bin headroom separately, sums voices in floating point, then rounds and saturates once to signed 16 bits. [Gain conversion and impulse mute](../../src/unknown_221490.cpp), [muted routes](../../src/unknown_2ae170.cpp), and [bin headroom](../../src/unknown_21e330.cpp).

| Bin | Stereo contribution at unity send level |
| --- | --- |
| 0 or 6, front left | 1 to left |
| 1 or 7, front right | 1 to right |
| 2, centre | 1/sqrt(2) to each side |
| 3, low frequency, and 10, shared auxiliary send | 1/2 to each side, full-band |
| 4 or 8, left surround | 1/sqrt(2) to left |
| 5 or 9, right surround | 1/sqrt(2) to right |
| 14, looping impulse | Dry at 1/2 to each side |
| 11 through 13 and 15 through 30 | Sum the dry routes of playing input buffers assigned to the bin. A send without a return contributes zero. A cycle contributes zero on the repeated path. |
| 31, selected voice input | Feed the stream's assigned buffer with its volume, routes and committed 3D settings. A paused or unassigned input contributes zero. |

The game's speaker-mode and split-send tables alternate between 0/1 and 6/7 for front, and 4/5 and 8/9 for rear. One stereo speaker mode replaces the 2/3 pair with repeated front routes using a -6.0206 dB contribution and a mute. The split-send table gives 10 a separate shared level. The table above chooses the stereo weights. In particular the impulse has a dry return for file and host playback. The driver puts it on bin 14 and opens its volume after filling the curve. Its unsigned-byte endpoints become **-16384 and +16256** on each output channel. [Speaker modes and send tables](../../src/unknown_2ae170.cpp), [impulse routing](../../src/unknown_221490.cpp), and [impulse writer](../../src/unknown_21e330.cpp).

A mono source feeds every listed pair. Stereo pairs consume left, right, left, right in list order, including repeated destinations. The game's stereo send builder appends two consecutive entries for a common bin. A level-only update changes every occurrence of its bin. With no specified list, mono feeds both fronts and stereo preserves its channels. With a selected voice input, the default sends mono directly or averages a stereo pair into that input. An explicitly empty list mutes all sends. Explicit dry sends can coexist with the selected voice send. The driver also starts numbered input buffers for bins 15 through 22, routing each group of four into 6 through 9, and configures separate returns for 23 through 25. Changes to those buffers take effect on the same sample clock. [Voice assignment and parallel sends](../../src/unknown_21fa80.cpp) and [numbered input buffers](../../src/unknown_21e4b0.cpp).

## Position and effects

Only a buffer created for 3D processing applies spatial gains. That includes an input buffer receiving a stream. The game converts listener and source coordinates to Y-up. The mixer takes the source position relative to the listener, projects its unit direction onto the normalized cross product of listener up and forward, and clamps the result `p` to [-1, 1]. Left and right gains are `sqrt((1-p)/2)` and `sqrt((1+p)/2)`. Their squared sum is one. A coincident source is centred. Missing or parallel listener axes use +X for right. Each output receives its pan gain after routing. Deferred listener and source writes take effect together at the settings commit. [Listener axes](../../src/unknown_21e330.cpp) and [voice position updates](../../src/unknown_221490.cpp).

For distance `d`, the near distance `n` has a floor of 0.001 game units. Inside `n`, gain is one. Outside it, a positive rolloff `r` gives `n / (n + r * (d-n))`. A positive far distance `f` adds a taper of `(f-d)/(f-n)` between near and far, with silence at and beyond far. An unset far distance leaves just the inverse-distance term. A source rolloff, including an explicit zero, overrides the listener rolloff. Zero disables the device distance attenuation. At rolloff one this follows the game's inverse-distance gain and linear taper. Positions and both bounds share one unit scale, so the listener's 3.048 distance conversion cancels in the ratios. Normal voice setup uses the largest float for both distances and zero rolloff. The game can supply distance and cone attenuation through its own gain calculation. [Distance and cone calculation](../../src/unknown_124f90.cpp), [voice defaults](../../src/unknown_221490.cpp), and [listener defaults](../../src/unknown_21e4b0.cpp).

The device retains listener and source Doppler factors and the source outside-cone volume. The game sets them to zero, supplies no velocity or cone-direction/angle setter to this device, and computes velocity-dependent pitch upstream. That pitch is audible through the normal stream pitch call. Additional device Doppler and directional cone processing are deferred. [Velocity calculation](../../src/unknown_124f90.cpp) and [application to playback pitch](../../src/unknown_12a1b0.cpp).

Also retained for later processing are the filter modes and coefficients, both oscillators, amplitude-envelope shape, the light spatial mode, direct/room and high-frequency levels, obstruction, occlusion, and the effects image's reverb. The envelope release time already determines the sample at which a pending flush stops. Effects storage still exposes 15 writable maps of 32,768 words, raw state bytes and per-effect reverb descriptions. The simulated first effect input uses bin 13. Reload clears the maps in place. [Effects input lookup](../../src/unknown_191270.cpp) and [reverb and envelope updates](../../src/unknown_21e330.cpp).

## Device contracts

- The default device is reference counted. Its capability words, speaker flags and reset counter start at zero. The game selects ordinary speakers. Final release reclaims remaining streams, buffers and effects.
- Buffers allocate zeroed storage or borrow the caller's allocation. Lock returns writable spans with at most one wrap. Seek takes a byte offset and clamps to the end. The reported byte cursor derives from source phase and block alignment. Stop holds position, pause freezes it, flag 1 loops, and replay from the end restarts at zero. Unformatted input buffers can remain active without sample memory.
- Stream submit copies the packet description and borrows its data and completion words. The game uses two slots. An accepted packet becomes pending with status `0x8000000a` and completed size zero. Natural completion writes the full byte count and status zero at the output-frame boundary. Rejected submissions leave the completion words alone. Capacity is bit 0, active playback bit 16, and paused or armed bit 17.
- The frame pump dispatches callbacks on its calling thread after removing the packet. A callback can refill the queue at that same frame, carrying fractional phase across the boundary. Starvation produces silence. A later submit starts fresh. Discontinuity marks the tail, an open empty segment can remain active, and synchronized resume starts all armed streams together.
- Synchronous flush returns outstanding packets before the game releases its cache entries. Extended flush uses the game's zero start time and release interval of 93.75 ticks per second, exactly 512 output frames per tick. Cancellation reports the consumed whole-byte prefix and a nonzero failure status. The game's callback suppresses refills on cancellation.

## Build and test

From the worktree root, run `python -P port/sound/test.py`. The runner accepts `--platform DIR --compat DIR --runtime DIR` for a different set of port layers. It needs Python 3, clang with both 32-bit targets, LLVM's symbol reader, GNU objcopy and the 32-bit host libraries. The optional host output loads its library dynamically. [PulseAudio playback interface](https://www.freedesktop.org/software/pulseaudio/doxygen/simple_8h.html), [sample format](https://www.freedesktop.org/software/pulseaudio/doxygen/sample_8h_source.html), and [playback direction](https://www.freedesktop.org/software/pulseaudio/doxygen/def_8h_source.html).

The runner compiles the device as C99 for i686 Linux and the game and its fixtures with the port's Microsoft ABI and fastcall default. It checks 55 named calls in eight game objects, five stream table methods, two decoder table methods, and the reset counter. `--baseline` inventories the callers. `--through game` runs the original 183 checks. The full run adds hand-calculated samples, short buffer and stream playback against a Python reference, and a real-clock wave capture. It also checks silent default output, wave precedence, missing-library fallback and a host open/close using only silence. The command log, summary, deterministic `mix-check.wav` and the game's `game-impulse.wav` are under `build/port/sound/`.

The game integration starts the original sound driver with 82 streams, 51 requested voices plus one routed effects voice, and 68 buffers. It fills the game's 1,000-byte impulse, plays and cancels resident cache chunks, drains a 64 KiB decoded silence packet, and releases all objects. The file test checks the header and every frame of a measured interval covering a whole impulse cycle, including the wrap. [Game integration fixture](game_test.cpp).

For the whole-game link, enroll `port/sound/*.c` with the compiler flags from `test.py` and the linker's normal test-file exclusion. The game always includes the original platform declarations. Until the platform header guards its four C++ object bodies, run `test.py --prepare --platform DIR` to generate the C view under `build/port/sound/include/`. The mixer passes interleaved stereo frames to the sink declared in `output.h`. The PulseAudio implementation occupies one production file and can be omitted from a file-only build.
