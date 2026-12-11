<!-- How to build, exercise and replace the native silent sound device. -->

# Silent sound device

The game can start its sound driver, play buffers, stream cached chunks and release its voices on a 32-bit Linux host. Playback follows the monotonic clock. The device needs no audio hardware.

| Implementation | Game calls | What the game sees |
| --- | ---: | --- |
| `device.c` | 14 | Default device, capabilities, speaker mode, listener, frame work, synchronized start, deferred settings and shutdown |
| `buffer.c` | 23 | Both creation paths, sample storage and lock spans, transport, volume, routing, filter and 3D settings |
| `stream.c` | 18 | Creation, packet queue, five table methods, pause, timed flush, pitch, routing, filter, oscillators and envelope |
| `decoder.c` | 3 | Creation and two table methods for finite, silent output from an in-memory source |
| `effects.c` | 4 | Image installation, raw state reads and writes, and high-level reverb |
| `common.c` and `state.h` | shared | Clock, serialization, format rates, ordered mix lists and host object storage |

There are 55 named entries in eight compiled game objects. Each C definition takes its public type from the platform header and the exact assembler spelling seen by the game. The stream table holds release in slot 1, status in 3, submit in 4, discontinuity in 5 and flush in 6. The decoder uses slots 1 and 4 for release and process. Those seven entries take the receiver in ECX and pop their stack arguments. The packet and decoder-read callbacks use the standard call convention. The game also imports one word counting processor resets.

## Build and test

From the worktree root, run the command for the available port layers.

```sh
python -P port/sound/test.py
python -P port/sound/test.py --platform DIR --compat DIR --runtime DIR
```

The runner needs Python 3, clang with both 32-bit targets, LLVM's symbol reader, GNU objcopy and the 32-bit host libraries. The three paths default to the sibling port directories. `--baseline` counts the calls from the compiled game and the source. `--through buffer`, for example, runs the startup, frame and buffer checks. The full run ends with the game's own driver. Objects, binaries, a command log with individual checks, and `summary.txt` are under `build/port/sound/`.

The native build uses clang targeting i686 Linux, `-m32 -std=c99 -mstackrealign -fms-extensions` and the platform declarations. The game and its tests use the Microsoft ABI in i686 ELF objects, with the port's fastcall default and its game-build define. The runner checks undefined names in the actual game objects with `llvm-nm` and checks direct and member uses in the source. Before linking, it maps complete Microsoft names to distinct ELF names as the whole-game linker does. Only a call whose checks all pass counts towards 62.

For the whole-game link, enroll `port/sound/*.c` and use the compiler flags in `test.py`. The linker's usual test exclusion omits the host observation file. While the platform header still exposes four C++ object bodies when included from C, run `test.py --prepare --platform DIR` first. The runner exposes just their forward declarations in a build-only C view, retaining the original records, packing, callbacks and function prototypes. A platform header with the four bodies guarded works directly. The game side always includes the original platform layer.

## Playback contracts

- **Buffers.** The initial byte count allocates zeroed sample storage. The impulse setup in `function_221490` instead supplies its own 1,000-byte pool block. Lock returns writable spans into the selected storage. A wrapping lock can return a second span at byte zero. The impulse writer fills the first span and omits the second pair of outputs. Owned allocations live until release, and attached memory belongs to the caller.
- **Cursors.** Elapsed host time advances the cursor in bytes. Compressed blocks use sample rate times bytes per block divided by samples per block, following `function_21e410`. PCM uses the format's byte rate, with sample rate times block alignment as a fallback. A one-shot reaches its size and clears playing bit 0. The impulse's flag 1 wraps its cursor. A pause freezes it, a seek sets its byte offset, and unformatted mix inputs stay active until stopped.
- **Streams.** Submit copies the packet descriptor and retains its completion pointers and context. The game's two-slot queue accepts packets even while paused. It sets accepted status to `0x8000000a` and the completed count to zero. Completed packets return their full byte count and status zero in FIFO order. Bit 0 reports capacity, bit 16 reports active playback and bit 17 reports a paused or armed channel. The frame pump and status calls account for elapsed time. The frame pump delivers callbacks on its calling thread. It removes finished packets before invoking the game so the callback can submit again.
- **Boundaries and flushing.** Discontinuity marks the tail of the current batch. The marked packets drain normally and a later submit can continue immediately. Synchronous flush accounts for elapsed playback and returns the remaining packets before the game releases its cache entries. The extended flush in `sound_stream_flush` returns immediately, stops accepting packets, and drains up to the release envelope, at 93.75 ticks per second. Each cancellation delivers its consumed byte count and a nonzero status. The game callback uses that status to suppress refills.
- **Settings.** Routing preserves all eight possible bin/volume pairs in order, including repeated bins. A level-only change updates every occurrence of the indicated bin. The properties readback includes the count and inline pairs. A voice input buffer reports playing while an unpaused stream feeds it. This lets the channel allocator observe the route installed by the game. Listener and source settings have pending and committed copies. The driver commits them together. Filters, volumes, headroom, both oscillator records, envelopes and output routes are retained. Stream pitch uses the game's 4,096 units per octave and changes packet timing.

## Values chosen where the game leaves a choice

| Area | Silent-device choice and caller evidence |
| --- | --- |
| Device | One default device with reference-counted creation. The four capability words and speaker flags start at zero. This selects the ordinary speaker path in `function_21e4b0`. The reset counter stays zero. Device shutdown frees the effect and impulse buffers the driver leaves attached. |
| Results | Success is zero. Rejected creations, invalid packet directions, full queues and cancellations use the platform's generic signed failure, `0x80004005`. Rejected packets keep their caller's completion words. A cancelled packet reports the whole bytes already consumed. |
| Buffers | Initial gain, headroom and spatial values are zero. An out-of-range lock returns empty spans. A lock covers at most one buffer length. A seek beyond the last byte pins to the end. Stop holds the current position and the next play at the end restarts at zero. |
| Streams | An empty open segment can await more input with the active bit set. A drained, marked segment becomes idle. A paused stream keeps taking packets up to capacity. A synchronized start uses one timestamp for all armed streams. The extended flush uses the zero start time supplied by all game callers. |
| Decoder | The type-2 channel supplies the output format, stereo 44,100 Hz, 16-bit PCM. A nonempty callback read produces one full requested buffer of zero samples. A short source read is padded through that request. The next request returns zero completed bytes so the codec releases the chunk. Encoded content and its actual decoded duration are unavailable to the silent backend. |
| Effects | The image has the 15 maps expected by `function_191420`. Each has 32,768 writable words, enough for the sum of two 16-bit byte fields used by `function_21f960`. The initial state is zero except for effect 1's input route. The silent routing choice is bin 13, inferred from `function_1914f0` and represented in the address range read by `function_191420`. Raw reads, writes and map pointers share the same bytes. High-level reverb has a separate saved description per effect. Reload resets the state in place. |

## Tests using the game's code

The family tests make the calls through `<xtl.h>`. A test-only clock makes single-byte boundaries, pause, pitch changes and simultaneous starts repeatable. Host observations check write-only settings and cursor position. They are excluded from the game link.

`game_test.cpp` runs the original driver, effects, impulse writer, codecs, cache and frame pump on the real host clock. It supplies the normal channel counts from `function_1253d0`, a pool, listener axes and resident cache pages. It checks 82 streams, 51 requested voices plus one routed effects voice, and 68 buffers. The impulse curve fills all 1,000 bytes of the game-owned block. Two cached chunks play through the real callback, which releases their locks and references. A second pair exercises the game's asynchronous flush. The in-memory codec fills a 64 KiB silent packet, observes end of input and drains. Shutdown returns the stream and buffer counts to zero.

The fixture provides traps for the unused cache-miss dependencies and the optional recovery path that would restart network voice after a processor reset. The runner keeps two inline game functions in generated build units so the other sound objects can link to them.
