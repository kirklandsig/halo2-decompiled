# The first match

Each group of files is a small program you can build with the game's compiler to see how a function comes to match
the original machine code. The compiler generates code at link time. It can put a function's body into a caller in
another file and choose which registers pass the arguments.

| Files | What they showed |
| --- | --- |
| [crc.cpp](crc.cpp), [its callers](crc_callers.cpp) | A function's own register arguments come out as in the original. |
| [distance_and_random.cpp](distance_and_random.cpp), [its callers](distance_and_random_callers.cpp) | The compiler drops the unused `file` and `line` arguments of `random_real_between`. In `distance3d` it adds the squares in the order written. |
| [game_state_memory.cpp](game_state_memory.cpp) and [.h](game_state_memory.h), [callers for speed](game_state_memory_callers_fast.cpp), [callers for size](game_state_memory_callers_small.cpp) | The compiler puts `game_state_reserve_block` inline in the caller built for speed. The callers built for size call it instead. |

1. Set up the Xbox development kit and the original executable as in [Build and check](../../../README.md#build-and-check).
   [match.py](../match.py) also needs Python's `capstone` package.
2. From the repository root, run the command at the top of the group's first file. The third command also builds
   [crc.cpp](crc.cpp).
3. Look for `MATCH` or `DIFF` beside each function (`GONE` for missing symbols) and a match count at the end.
   The first two groups should each print `2/2 match`. In the third, expect `DIFF` for `game_state_malloc_aligned`
   and exit 1. One instruction adds two registers in the opposite order.
   [The game's source](../../../src/saves/game_state_memory.cpp) has the version that matches.
