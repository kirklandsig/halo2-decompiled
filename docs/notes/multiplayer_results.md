# Multiplayer results

[`g_game_results`](../../config/globals.csv) starts at `0x510ca0`. The first `0x10` bytes
track recording and events. The block used for server uploads starts at `valid`, address
`0x510cb0`. The whole `s_game_results` structure takes `0xdce8` bytes. The part starting
at `valid` takes `0xdcd8` bytes. The host builds updates for other machines from changes between
[`s_game_results_snapshot`](../../include/game_results_snapshot.h) records.

| Member | Offset from the whole object's start |
| --- | --- |
| `valid` | `0x10` |
| `options` | `0x148` |
| `player_records` | `0x360` |
| `players` | `0x394` |
| `teams` | `0xdd4` |
| `counters` | `0xf54` |
| `samples` | `0x4f94` |
| `addresses` | `0xdc34` |

The union gives two ways to read the variant and players. The map path extends into the first
`0x20` bytes of `player_records`. The first of the 16 player views starts four bytes into the
entries array. The last view reaches four bytes into `unknowna70`.
`game_results_get_player_view` adds that displacement in bytes before indexing by player.

With `GAME_BUILD`, `g_game_results_player_records` names the member of the whole object. The
matching build declares it separately. The accessor accounts for the same displacement in both
builds.

[game_results_object.h](../../include/game_results_object.h) · [game_results_record_and_updates.cpp](../../src/game_results_record_and_updates.cpp) · [packed_game_results.cpp](../../src/packed_game_results.cpp)
