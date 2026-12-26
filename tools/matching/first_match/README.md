# The first match

On 1 October 2026 nobody knew whether this build of the game could be matched at all. Its compiler generated the code of
the whole program at once, when it was linked: functions go inline across files, and calls between them take their
arguments in whatever registers suit. As far as we know no project had matched such a build before.

These files answered the question. Each group is a small program for the original compiler, whose functions are then
compared with the game's:

| Files | What they showed |
| --- | --- |
| [crc.cpp](crc.cpp), [its callers](crc_callers.cpp) | A function's own register arguments come out as in the original. |
| [distance_and_random.cpp](distance_and_random.cpp), [its callers](distance_and_random_callers.cpp) | So do arguments that the compiler leaves out, and the order in which a sum is worked out follows the source. |
| [game_state_memory.cpp](game_state_memory.cpp) and [.h](game_state_memory.h), [callers for speed](game_state_memory_callers_fast.cpp), [callers for size](game_state_memory_callers_small.cpp) | Whether a function goes inline depends on how its caller was compiled, and this can be repeated file by file. |

The command that builds and compares a group stands at the head of its first file. It needs the console's development kit
([START_HERE](../../../docs/START_HERE.md)). The names are those of today's source, where all of these functions match.
