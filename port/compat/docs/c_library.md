# The C library

The game calls some 70 functions of the C library. `compat/` has its own small headers for them, each
with only the names the game uses and every function `__cdecl`: with the fastcall default, the host's
headers would have the game pass its arguments in the wrong places. The functions themselves come from
the host except for the calls in `compat/msvc_runtime.c` and its private headers in `compat/runtime/`.

- **Microsoft's names**: the prints with a limit, the compares that ignore case, the control word
  of the floating-point unit. `%e`, `%f` and `%g` print as the console's library did: 17 digits
  first, then rounded half up, `1.#INF` for infinity, three digits in the exponent.
- **16-bit text.** A Linux C library's wide text has 32 bits a letter, so the wide calls go to the
  port's own there, under `port_` names.
- **`new` and `delete`.** `new` gives null when there is no memory. `delete` refuses an address
  that `new` did not give and stops the program with a line that names it: such an object lives in
  one of the game's own pools and would damage the heap.

## The 64-bit helpers

clang divides a 64-bit number on a 32-bit processor by a call to Microsoft's helper: `_alldiv`,
`_aulldiv`, `_allrem`, `_aullrem`, and no other. The runtime has all four on Linux; Windows brings
its own. Each reads its arguments one at a time, as the game's stack may leave them off a 16-byte
boundary, where one read of both would fault.

## The host's C library

Four calls do something else on the host than the game relies on. The game gets the port's own for
them, by a name given in the header; the port's own code keeps the host's.

| Call | What the game relies on | The host |
| --- | --- | --- |
| `rand` | 0 to 32767, by the generator Microsoft publishes | Linux: another one, up to 2,147,483,647 |
| `memcpy` | a copy of a fixed size goes forward, so a cleared first entry can be spread over a table; any other may overlap | Linux: neither is promised |
| `fopen` | the console's paths, `d:\...` | cannot open them, on either system |
| `qsort` | the order of equal entries, which a player sees | each library has its own |

## The sort

All 11 files that call `qsort` use `port_qsort` on both systems. It handles inconsistent comparisons,
and leaves equal entries in the order of the game's own quicksort (`src/array_sort.cpp`), the nearest
there is to the console library's. Four equal players appear second, third, fourth, first; of nine and
more the first and the middle one change places. A real console's lobby has yet to be checked.

## Host differences

`compat/host_differences_test.py` measures two differences that could matter between Linux and Windows.
Library functions can differ in the last bit of a double, and Linux's `exp` and `pow` lose more at the game's
53-bit precision; 2,400,000 samples agreed as floats. On an x86 the game's sines, arc tangents and logarithms
are the processor's instructions, as on the console (`compat/math.h`). Both builds call `pow` for powers of two.

Approximate reciprocals and inverse roots can differ between processors. With `HALO2_PORT_RECIPROCAL=table`, the
intrinsics and the assembly replacements in `compat/runtime/reciprocal_blocks.h` use one Intel processor's
results (`compat/reciprocal.h`). The console's are unknown.

The game's waits for graphics memory count on a processor clock of 733 MHz; a 3 GHz one would cut them to a
quarter. The runtime [brings the count to that rate](#the-processors-time-stamp-counter).

The game also fixes values that would otherwise depend on earlier uses of the stack.

- `src/hs_evaluation.cpp` zero-extends byte results and sign-extends short results from script functions.
- `src/render_single_views.cpp` sets the menu model's fog flag so it draws clear of earlier fog.
- `src/sound_play_requests.cpp` fills the location marks compared byte for byte when sharing a voice.
- `src/havok_weld_entry_append.cpp` gives a contact without a place the distance 0, by which contacts are sorted.

## The processor's time stamp counter

The game reads the processor's counter with the instruction for it (`rdtsc`), in ten
places of its source that reach 58 files, and takes it to run at the console's
733,333,333 a second. A PC's runs at a rate of its own, mostly two to five billion.
With the PC's count these would go wrong:

| Reader | What it does with the count |
| --- | --- |
| the waits for memory from the texture cache (`include/texture_cache_allocation_retry.h`, which 13 files include) | try again for a tenth of a second or a whole one, then give up. On a 3 GHz PC they would give up after a quarter of it |
| the game's timing counter (`src/timing_counters_and_fixups.cpp`) | gives seconds |
| the physics library's clock (`src/havok_processor_clock.cpp`) | measures the counter's rate itself, so it was right with any |
| the physics library's marks (`include/havok_timer_marks.h` and five files with a copy) | write the count beside the name of each phase of a step, while the library's own profiler is attached. Nothing in the game attaches it |

On many PCs the counter also begins again at 0 after a sleep. The game takes a time that has gone
back for none, so a wait that a sleep fell into would last for as long as the PC had been on.

So the port answers with the steady clock, at the console's rate. The `rdtsc` macro in `msvc.h`
puts a call of `port_time_stamp_in_place` (`runtime/clock_threads.c`) behind the instruction, which
leaves that count in EDX:EAX and changes no other register. A reading takes some 0.2 microseconds,
and there are six in the first four minutes of a campaign.

`python3 port/runtime/test.py --family time_stamp_test.cpp` runs the game's own timer,
wait and physics clock against the steady clock, and builds every game file that names
the instruction to see that the call follows each one.
