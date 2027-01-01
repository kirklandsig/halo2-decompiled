# The C library

This page explains which C library the game calls and where the port supplies its own functions.
Its last two sections cover values left on the stack and the processor's time stamp counter.
On x86 the game uses fastcall by default. The small headers in `compat/` declare the C library calls
`__cdecl` so the game passes their arguments on the stack.

Most calls go to the host's library. On x86 Linux, `port/link/game_runtime.c` aligns the stack before
passing calls on. `compat/msvc_runtime.c` and its private headers in `compat/runtime/` supply the
following functions.

- **Microsoft's names.** The port supplies length-limited printing, case-insensitive comparisons
  and access to the floating-point control word. For `%e`, `%f` and `%g` it rounds half up twice,
  first to 17 significant digits, then to the requested precision, up to 512. It uses three digits in the
  exponent. At the default precision, positive infinity prints as `1.#INF` with `%g`,
  `1.#INF00` with `%f` and `1.#INF00e+000` with `%e`.
- **16-bit text.** On Linux `wchar_t` has 32 bits in the host's library and 16 in the game.
  `compat/port_crt.h` gives the game's wide string calls the prefix `port_` so they reach
  the port's 16-bit functions.
- **`new` and `delete`.** `new` returns null if allocation fails. The port records the addresses
  it returns. If `delete` gets a non-null address absent from that record, it prints the address
  and the caller and stops the program. The object may belong to a game pool or have been deleted already.

## The 64-bit helpers

For 64-bit division on 32-bit x86, clang calls `_alldiv` for signed numbers and `_aulldiv` for
unsigned ones. The corresponding remainder calls are `_allrem` and `_aullrem`. Windows supplies
all four. On Linux the port supplies them and reads the arguments separately. A single aligned
16-byte read of both can fault because the game's stack is aligned to only 4 bytes.

## The host's C library

The game's headers redirect `fopen` and `qsort` on all systems. On 64-bit ARM they also redirect
`fseek` to widen the game's signed offset from 32 to 64 bits and `vsprintf` to `port_values_sprintf`
for the game's argument list. Linux also redirects `rand` and variable-size
`memcpy` calls. `port_memcpy` uses `memmove` so the source and destination can overlap. For constant
sizes `compat/string.h` copies forwards, four bytes at a time and then a byte at a time. The port's
own C code calls the host's library directly, on Windows by way of `port/runtime/host_windows.h`.

| Call | What the game relies on | The host |
| --- | --- | --- |
| `rand` | 0 to 32767, by the generator Microsoft publishes | Linux: another one, up to 2,147,483,647 |
| `memcpy` | a copy of a fixed size goes forward, so a cleared first entry can be spread over a table; any other may overlap | promises neither, on either system |
| `fopen` | the console's paths, `d:\...` | cannot open them, on either system |
| `qsort` | the order of equal entries, which a player sees | each library has its own |

## The sort

The game's `qsort` calls go to `port_qsort` in `compat/runtime/sort.h`. List the callers with
`git grep -l 'qsort(' -- src`. It bounds each scan even when the comparison gives inconsistent answers. For ties it
follows the game's own quicksort (`src/base/array_sort.cpp`). Four players on the same team appear in slot order 2, 3,
4, 1. With nine or more equal entries, the first and the middle entry trade places. The order in a real console's
lobby is still unverified.

## Host differences

`python3 port/compat/host_differences_test.py` measures how the 32-bit Linux C library orders ties
and rounds mathematical results. It repeats the calculations at the game's 53-bit x87 precision.
It prints differences for inspection. Exit 0 means the builds and runs succeeded.

On x86 the game's sines, arc tangents and logarithms use the processor's own instructions
(`compat/math.h`). The Linux and Windows builds both call `pow` for powers of two.

Approximate reciprocals and reciprocal square roots can differ between processors. On x86,
`HALO2_PORT_RECIPROCAL=table` makes the vector calls and assembly replacements use tables from
one Intel processor (`compat/reciprocal.h`). ARM always uses the tables. The console's results
are unknown.

## Values left on the stack

The game's source sets some values that would otherwise depend on earlier uses of the stack.

- `src/scripts/hs_evaluation.cpp` zero-extends byte results and sign-extends short results from script functions.
- `src/rendering/render_single_views.cpp` sets the menu model's fog flag and clears its scaling flag, so it draws clear of
  earlier fog and its shaders get a copy of the screen.
- `src/sound/sound_play_requests.cpp` clears the padding and both gains in a sound marker.
  The game compares the whole marker byte for byte when deciding whether to share a voice.
- `src/physics_library/compound_contacts/physlib_weld_entry_append.cpp` clears each new entry.
  If no contact is found, the entry sorts with a separation of zero.

## The processor's time stamp counter

The game reads the processor's time stamp counter with `rdtsc`. Its timing code
assumes 733,333,333 ticks a second. A PC's counter can run at a different rate.
Here is how the game uses the count.

| Reader | What it does with the count |
| --- | --- |
| the waits for memory from the texture cache (`include/rendering/texture_cache_allocation_retry.h`, find its users with `git grep -l texture_cache_allocation_retry.h -- 'src/*.cpp'`) | retry a set number of times before checking the elapsed time against a tenth of a second or a whole second. A counter running at 3 GHz would reach either limit in about a quarter of the intended time |
| the game's timing counter (`src/base/timing_counters_and_fixups.cpp`) | gives seconds |
| the physics library's clock (`src/physics_library/base/physlib_processor_clock.cpp`) | measures the counter's rate against the system performance counter on first use |
| the physics library's marks (`physlib_timer_marks.h` and the copies in `git grep -l rdtsc -- 'src/physics_library/*.cpp' ':!*/physlib_processor_clock.cpp'`) | write the count beside the name of each phase of a step, while the library's own profiler is attached. Nothing in the game attaches it |

A PC's counter can also reset during sleep. The texture cache treats a negative elapsed time as zero,
so its wait could then continue until the counter catches up.

The port therefore replaces the count. `port_time_stamp` in `port/runtime/clock_threads.c` uses the
steady clock and counts 11 ticks per 15 nanoseconds. On x86 the `rdtsc` macro in `msvc.h` calls `port_time_stamp_in_place`
immediately after the instruction. It replaces the count in EDX:EAX and preserves the other
registers and flags. On ARM, `x86_rdtsc` calls `port_time_stamp` directly.

`python3 port/runtime/test.py --family time_stamp_test.cpp` runs the game's own timer,
wait and physics clock against the steady clock. It also checks the assembly of each
`.cpp` file that names `rdtsc` and one caller of each header that names it.
Each reading must call `port_time_stamp` directly or `port_time_stamp_in_place`
immediately after `rdtsc`. The test exits with status 0 on success.
