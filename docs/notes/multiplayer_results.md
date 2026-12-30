# Multiplayer results

[`g_game_results`](../../config/globals.csv) holds the match results. In the console
executable it starts at `0x510ca0`. The first `0x10` bytes
track recording and events. The block used for server uploads starts at `valid`, address
`0x510cb0`. The whole `s_game_results` structure takes `0xdce8` bytes. The part starting
at `valid` takes `0xdcd8` bytes. The host compares two
[`s_game_results_snapshot`](../../include/game_rules/game_results_snapshot.h) records to build an update.
[`game_results_build_update`](../../src/game_rules/game_results_record_and_updates.cpp) includes the
start time whenever present and the end time in final results, even if those times have not changed.

For a [late arrival](../../src/network/simulation/README.md#joining-during-play), the host starts with
an empty snapshot for that client. In [simulation_remote_machine_view.cpp](../../src/network/simulation/simulation_remote_machine_view.cpp),
`simulation_view_baseline_send` sends the changes and `apply_results_update` applies them on the client.
The [live score table](../../src/game_rules/README.md#how-a-match-counts-its-score) travels separately as an entity.

| Member | Offset from the whole object's start |
| --- | --- |
| `valid` | `0x10` |
| `options` | `0x148` |
| `player_records` | `0x360` |
| `players` | `0x394` |
| `teams` | `0xdd4` |
| `counters` | `0xf54` |
| `events` | `0x4f94` |
| `machines` | `0xdc34` |

One union holds the game rules as the byte array `options` and names two fields in them,
`game_type` and `variant_flags`.
Another exposes the map path, times and players together or as a path prefix followed by
[`player_records`](../../include/main/globals.h). The map path extends into the first `0x20` bytes
of `player_records`. Each of the 16 player views starts at `active`, four bytes into
its `entries` element. The last four bytes of each view hold the player's standing,
one spare byte and the low 16 bits of the score. They occupy the start
of the next entry or, for the last player, `last_player_result`.
`game_results_get_player_view` adds that displacement in bytes before indexing by player.

With `GAME_BUILD` enabled, `g_game_results_player_records` names `g_game_results.player_records`.
Otherwise the header declares it as a separate variable. The accessor uses the same four-byte
offset in both builds.

[game_results_object.h](../../include/game_rules/game_results_object.h) · [packed_game_results.cpp](../../src/network/online/packed_game_results.cpp)
