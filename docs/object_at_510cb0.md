# One 0xdcd8-byte object at 0x510cb0, in many repo pieces

This note describes the split bindings at the time of the investigation. The current
[results object](../include/game_results_object.h) includes the 0x10 bytes before
the block and checks the layout of the whole 0xdce8 bytes. The player accessor
still accounts for the four-byte displacement described below. The older global
names and line numbers here document the evidence for that layout.

Retail data covered: `0x510cb0`–`0x51e987`, 0xdcd8 bytes of `.data`. This
document is about data, not one function. It is offered to lane H
(`0x190000`–`0x19ffff`, issue #9), two of whose drafts are disabled because of
it (`src/game_results_record_and_updates.cpp`, in the `#if 0` block at `:1388`–`:1634`):

- `0x195a40` (1,100 bytes, `todo`, no source in `config/functions.csv`):
  "Disabled: the contiguous 0xdcd8-byte results object still has split shared
  bindings" (`:1527`–`1528`).
- `refresh_results_195ed0`, a second draft of `0x195ed0` (1,210 bytes,
  `todo`): "Disabled: the contiguous results object still has split shared
  bindings" (`:1436`). The live draft of `0x195ed0` (`:916`) is compiled and
  uses the split names.

In short:

1. Retail treats `0x510cb0`–`0x51e987` as **one object**. `0x195a40` clears it
   with one `rep stosd`, six retail functions load its base `0x510cb0` as an
   immediate, and the matched `online_result_upload_game_results` packs all of it (see
   [Boundary](#boundary)).
2. The repo **already has a type for the whole object**, `s_grs_source`
   (`src/packed_game_results.cpp:596`), with a field at every offset retail uses.
   But it **defines the object as thirteen globals in four files**, plus five
   `#define`d names into them, and reads it through eight more partial views
   (see [The repo's pieces](#the-repos-pieces)).
3. One piece disagrees with retail's layout: `g_game_results_player_records` starts 0x20 bytes
   inside a copied string and its records 4 bytes early. And `g_game_results_valid` is a
   `byte` whose address is passed as the whole object (see
   [Findings](#findings)).
4. Every piece is at the right address, so one object of `s_grs_source`'s
   shape, 4 bytes longer, could replace them, with the existing names as
   `#define`s (see [A possible binding](#a-possible-binding)).

**Analysis only:** this document adds no source, and nothing in it has been
built or checked against retail with the original compiler. Names are
provisional; offsets are relative to `0x510cb0` unless an absolute address is
given.

## Boundary

- **The clear.** `0x195a40` begins `xor eax, eax; mov ecx, 0x3736;
  mov edi, 0x510cb0; rep stosd` (`0x195a44`–`0x195a50`): 0x3736 dwords, 0xdcd8
  bytes, to `0x51e987`.
- **Before it** lie four fields of the same object (`include/game_results_object.h`)
  that the same function writes on their own: `0x510ca0` and `0x510ca1` (bytes, `0x195e6f`, `0x195e76`),
  `0x510ca4` (`0x195a53`; the next sample slot, used by `0x197120`) and
  `0x510ca8` (`0x195a5d`, the result of the `time` call at `0x195a58`). They
  are not cleared, and nothing in `0x510cac`–`0x510caf` is referenced.
- **After it**, `0x51e98c` is `real g_motion_sensor_pulse_scale` (`src/radar_blips.cpp:140`,
  written at `:499` and `:501`). `0x195ed0` (`0x19637a`) and `0x1994a0`
  (`0x1994b9`) compare a pointer with `0x51e98c` only as the end of a loop over
  the address entries' `+8` byte (see the table). Nothing references
  `0x51e984`–`0x51e98b`.
- **The base as a pointer.** Retail loads `0x510cb0` as an immediate in
  `0x195a40` (`0x195a4b`, `0x195ba1`, `0x195bb6`), `0x195ed0` (`0x1962f6`),
  `0x196390` (`0x1963a4`, `0x1963bc`, `0x1963e3`, `0x196415`), `0x196430`
  (`0x196431`, `0x19645d`), `0x196470` (`0x196766`) and `0x199460`
  (`0x199461`). The repo's sources pass `&g_game_results_valid` at
  `src/game_results_record_and_updates.cpp:989` (in the `todo` `0x195ed0`) and at `:1037`,
  `:1042`, `:1046`, `:1057`, `:1105`, `:1133`, `:1139` and `:1320` (in the
  matched `0x196390`, `0x196430`, `0x196470` and `0x199460`).
- **The whole object packed.** `online_result_upload_game_results` (matched,
  `src/online_storage.cpp:474`–`479`) receives `&g_game_results_valid` (`:1057`), passes it
  to `packed_grs_write` as `s_grs_source const *` and sends the packed record
  as `"application/x-halo2pcr"`.

## The layout

From every retail instruction whose absolute address operand falls in the
block (210 references in 47 functions, 41 of them `matched`; see
[Evidence](#evidence)), and from `0x195a40`'s copies. "Global" is the repo's
defined global or `#define` at that address; every row also has an
`s_grs_source` field at the same offset (listed after the table).

| Offset | Address | Size | What it holds | Retail evidence | Global |
| --- | --- | --- | --- | --- | --- |
| `+0` | `0x510cb0` | 1 | Valid flag; set last by `0x195a40` | `mov byte ptr [0x510cb0], 1` at `0x195e60` | `g_game_results_valid` (`src/globals.cpp:39`) |
| `+1` | `0x510cb1` | 1 | Final flag | referenced by 26 functions; written by `0x196390` (`0x196395`) | `g_game_results_final` (`src/globals.cpp:40`) |
| `+2` | `0x510cb2` | 1 | A flag | 2 functions | `g_game_results_incomplete` (`src/game_results_record_and_updates.cpp:835`) |
| `+3` | `0x510cb3` | 1 | Not referenced | — | — |
| `+4` | `0x510cb4` | 4 | The options' `+0x138`, which `matchmaking_hopper_get` takes | `0x195aa2` | — |
| `+8` | `0x510cb8` | 9 × 0x20 | Nine UTF-16 strings of 16 characters, from the variant's nine 0x10-byte strings at `+0xc` | the loop `0x195b07`–`0x195b25` (`function_140440`, end `0x510dd8`) | — |
| `+0x128` | `0x510dd8` | 3 × 1 | Three flags from the variant's first dword (5, 2 or 4; 5, 3 or 4; 5) | `0x195ade`, `0x195afe`, `0x195abe` | — |
| `+0x12b` | `0x510ddb` | 1 | Team mode: `+0x180` bit 0 | `0x195be1`; written also by `0x195ed0` (`0x195f22`) | `g_game_results_has_teams` (`src/game_results_record_and_updates.cpp:850`) |
| `+0x12c` | `0x510ddc` | 4 | Not referenced | — | — |
| `+0x130` | `0x510de0` | 4 | The options' `id_a` (`+0x10`) | `0x195a89`, `0x195b2a` | `g_game_results_round_id_low` (`src/game_results_record_and_updates.cpp:836`) |
| `+0x134` | `0x510de4` | 4 | The options' `id_b` (`+0x14`) | `0x195a92`, `0x195b33` | `g_game_results_round_id_high` (`:837`) |
| `+0x138` | `0x510de8` | 0x130 | A copy of the options' `+0x13c`–`+0x26b` | `rep movsd`, `ecx` = 0x4c, `0x195b38`–`0x195b48` | — |
| `+0x17c` | `0x510e2c` | 4 | (in that copy) the options' `mode_180` | read at `0x196aa6` (in `0x196a90`) | `g_game_results_game_type` (`src/globals.cpp:41`) |
| `+0x180` | `0x510e30` | 4 | (in that copy) the options' `variant_flags` | `0x195bda` | `g_game_results_variant_flags` (`src/globals.cpp:42`) |
| `+0x268` | `0x510f18` | 4 | The options' `position_b` (`+0x20`) | `0x195b4d` | — |
| `+0x26c` | `0x510f1c` | 0x104 | A copy of the options' `+0x24`–`+0x127` (`name[0x100]` and 4 bytes) | `rep movsd`, `ecx` = 0x41, `0x195b53`–`0x195b60` | inside `g_game_results_player_records` from `0x511000` (see [Findings](#findings)) |
| `+0x370` | `0x511020` | 8 | A flag (byte) and a dword | 4 and 6 functions | `g_game_results_began_at` (`include/game_results_snapshot.h:136`) |
| `+0x378` | `0x511028` | 8 | A flag (byte) and a dword | 3 functions | `g_game_results_ended_at` (`include/game_results_snapshot.h:137`) |
| `+0x380` | `0x511030` | 4 | Bytes `+0x380`–`+0x382`, read only through a pointer, by the matched `0x1c59a0` (`0x1c5a9f`, `0x1c5aab`, `0x1c5ab7`) | — | inside `g_game_results_player_records.entries[0]` |
| `+0x384` | `0x511034` | 16 × 0xa4 | Player records: `+0` active, `+1` address index, `+0x8c` team, `+0xa0` a byte | `mov ebp, 0x511035` with `[ebp - 1]` (`0x195b62`, `0x195b7a`); `mov esi, 0x511034` (`0x1965bd`, `0x1973a6`); the team at `0x195c0b` | `g_game_results_player_records.entries` (4 bytes early), `game_results_get_player_view()` |
| `+0xdc4` | `0x511a74` | 16 × 0x18 | Team entries: `+0` active, `+1`, `+2` short, `+4` short, `+8` dword, `+0xc` 12 bytes | `[eax*8 + 0x511a74]` … `+0x511a80` (`0x195c1b`–`0x195caa`), with `eax` = team × 3 (`lea eax, [ecx + ecx*2]` at `0x195c18`) | `g_game_results_teams[16]` (`src/game_results_queries.cpp:16`) |
| `+0xf44` | `0x511bf4` | 0x4040 | Two-byte counters: 16 × 0x1b5 per player, then 16 × 16 × 2, then 16 × 45 | `mov esi, 0x511bf4` (`0x196674`); `add esi, 0x511bf4` (`0x157dab`, `0x157fc7`) | `g_game_results_counters` (`src/globals.cpp:43`) |
| `+0x45e4` | `0x515294` | 0x400 | (in the counters) the 16 × 16 × 2 block | `mov esi, 0x515294` (`0x1966cd`) | `g_game_results_versus_counters` (`include/globals.h:754`) |
| `+0x49e4` | `0x515694` | 0x5a0 | (in the counters) the 16 × 45 block | `mov eax, 0x515694` (`0x158204`) | — (`include/globals.h:736` mentions it) |
| `+0x4f84` | `0x515c34` | 1000 × 0x24 | Samples (`g_game_results_event_index` counts them) | `lea edi, [edi*4 + 0x515c34]` at `0x19713e` (in `0x197120`) | `g_game_results_events[1000]` (`src/game_results_recording.cpp:21`) |
| `+0xdc24` | `0x51e8d4` | 16 × 11 | Machine addresses: 6-byte address, `+6` used, `+7`–`+10` flags | `mov ebp, 0x51e8db` (`0x195d25`); loops from `0x51e8dc` to `0x51e98c` (`0x196300`/`0x19637a`, `0x1994a2`/`0x1994b9`) | `g_game_results_machines[16]` (`src/game_results_record_and_updates.cpp:14`) |
| `+0xdcd4` | `0x51e984` | 4 | Not referenced; cleared by `0x195a40` | — | — |

Notes on the table:

- **The copies' sources** are `g_current_game_options` (`s_game_options_view`,
  `include/globals.h:43`); `ebx` holds it from `0x195a80`. The variant is what
  `matchmaking_hopper_get` returns for the value at the options' `+0x138`
  (`0x195aa9`–`0x195aaf`).
- **`+0x17c` and `+0x180`** fall inside the 0x130-byte copy, at its `+0x44` and
  `+0x48`, so they are the options' `+0x180` (`mode_180`) and `+0x184`
  (`variant_flags`). `0x195a40` reads `+0x180`'s low byte back for the team mode
  (`mov al, byte ptr [0x510e30]` at `0x195bda`, `and al, 1` at `0x195bdf`,
  stored at `0x195be1`); `game_results_queries.cpp:62` reads `+0x17c` as the
  game type.
- **The counters' parts** are at the offsets `s_game_results_counters` gives them
  (`include/globals.h:737`–`754`): `0x511bf4 + 16 × 0x1b5 × 2 = 0x515294`, and
  `0x515294 + 0x400 = 0x515694`. `0x515694 + 16 × 45 × 2 = 0x515c34`, where the
  samples begin.
- **`s_grs_source`'s fields** at those offsets (`src/packed_game_results.cpp:596`):
  `unknown0000[4]` (`+0`–`+3`), `playlist_slot`, `unknown0008` (`s_block20x9`),
  `is_party_limited`–`uses_team_parties`, `unknown012b[5]`, `unknown0130`, `unknown0134`,
  `unknown0138` (`s_vr_source`, whose `unknown44` and `unknown48` are `+0x17c`
  and `+0x180`) and `unknown0210`, `map_id`, `map_path`
  (`s_block104`, 0x41 dwords), `has_start_time`–`end_time`,
  `unknown0380`–`unknown0383`, `players[16]` (`s_pgd_source`),
  `teams[16]` (`s_grs_entry_source`), `statistics` (`s_sta_source`),
  `events` (`s_block8ca0`, 0x2328 dwords) and `machines[16]`
  (`s_grs_mac_source`, 11 bytes). It ends at `+0xdcd4`, 4 bytes before the end
  of retail's clear.

## The repo's pieces

**Defined globals (thirteen, in four files):**

| Global | Declared as | Defined at | Covers |
| --- | --- | --- | --- |
| `g_game_results_valid` | `byte` | `src/globals.cpp:39` | `+0` |
| `g_game_results_final` | `byte` | `src/globals.cpp:40` | `+1` |
| `g_game_results_incomplete` | `byte` | `src/game_results_record_and_updates.cpp:835` | `+2` |
| `g_game_results_round_id_low`, `g_game_results_round_id_high` | `long` | `src/game_results_record_and_updates.cpp:836`–`837` | `+0x130`, `+0x134` |
| `g_game_results_has_teams` | `byte` | `src/game_results_record_and_updates.cpp:850` | `+0x12b` |
| `g_game_results_game_type`, `g_game_results_variant_flags` | `dword` | `src/globals.cpp:41`–`42` | `+0x17c`, `+0x180` |
| `g_game_results_player_records` | `s_game_results_player_records` (0xa74 bytes) | `src/globals.cpp:44` | `+0x350`–`+0xdc3` |
| `g_game_results_teams` | `s_game_results_team_entry[16]` | `src/game_results_queries.cpp:16` | `+0xdc4`–`+0xf43` |
| `g_game_results_counters` | `s_game_results_counters` (0x4040 bytes) | `src/globals.cpp:43` | `+0xf44`–`+0x4f83` |
| `g_game_results_events` | `s_game_results_event_words[1000]` | `src/game_results_recording.cpp:21` | `+0x4f84`–`+0xdc23` |
| `g_game_results_machines` | `s_game_results_machine[16]` | `src/game_results_record_and_updates.cpp:14` | `+0xdc24`–`+0xdcd3` |

**`#define`d names into them:** `g_game_results_began_at` and `g_game_results_ended_at` into `g_game_results_player_records`
(`include/game_results_snapshot.h:136`–`137`), and `g_game_results_medal_counters`, `g_game_results_category_counters` and
`g_game_results_versus_counters` into `g_game_results_counters` (`include/globals.h:752`–`754`).

**Views of the object through a pointer:**

| View | Where | Used by | What it names |
| --- | --- | --- | --- |
| `s_grs_source` | `src/packed_game_results.cpp:596` | `packed_grs_write` (`0x1c59a0`), through `online_result_upload_game_results`'s cast (`src/online_storage.cpp:477`) | Every section, to `+0xdcd4` |
| `s_match_player_rating_collection` | `src/online_session_and_ratings.cpp:539` | `online_round_build_statistics`, `matchmaking_rating_player_change` | `+4` `key`, `+0x12b` `team_mode`, `+0x384` `players[16]` (`s_match_player_rating_entry`, 0xa4 bytes, `team` at `+0x8c`), `+0xdc4` `teams[16]` (`s_match_rating_entry`, 0x18 bytes) |
| `s_match_rating_collection` | `src/online_session_and_ratings.cpp:463` | `matchmaking_rating_team_change` | `+0xdc4` `entries[16]` |
| `s_results_globals_view` | `src/game_results_record_and_updates.cpp:722` | `game_results_find_host_machine` | `+0xdc24` `addresses[16]` |
| `s_results_players_view` | `src/game_results_record_and_updates.cpp:757` | `game_results_update_player_machines` | `+0x384` `players[16]` (`s_results_player_slot`, `:750`) |
| `s_address_table` | `src/game_results_record_and_updates.cpp:663` | `game_results_add_machine`, `game_results_find_machine`, `game_results_update_player_machines`; cast by `online_round_report_results` and `online_round_build_statistics` (`src/online_session_and_ratings.cpp:1793`, `:1395`) | `+0xdc24` `entries[16]` of 11 bytes |
| raw `byte *results` offsets | `online_round_report_results` (`src/online_session_and_ratings.cpp:1779`) and the disabled `game_results_start` | — | `results + 4`, `+ 0x130`, `+ 0x134`, `results[2]`, … |
| `s_results_update_storage` | `src/game_results_record_and_updates.cpp:1401` (in the disabled block) | the disabled `refresh_results_195ed0` | The whole object, to `+0xdcd4` |

**Views of one record:** `s_game_results_player_view` (`include/globals.h:715`,
through [`game_results_get_player_view()`](../include/game_results_object.h)) and `s_game_results_player`
(`src/game_results_record_and_updates.cpp:875`), both 0xa4 bytes from `+0x384`.
`s_game_results_snapshot` (`include/game_results_snapshot.h:40`) is not a view of this object
but a 0x4cc0-byte record that mirrors four of its sections (16 records, 16
team entries, the 0x4040 bytes of counters, 16 addresses).

## Findings

- **`s_game_results_player_records` (`g_game_results_player_records`) does not match retail's layout.**
  Retail references nothing in `0x511000`–`0x51101f`: those 0x20 bytes are the
  end of the 0x104-byte copy at `+0x26c`, which runs to `0x51101f`
  (`0x195b53`–`0x195b60`). Its `entries[16]` (0xa4 bytes from `+0x30`,
  `include/globals.h:755`–`761`) start at `0x511030`, 4 bytes before retail's
  first record at `0x511034`, so its `unknowna70[4]` is the last 4 bytes of
  record 15. `game_results_get_player_view()` adds the 4 back in `include/game_results_object.h`.
  `s_grs_source`, `s_match_player_rating_collection` and
  `s_results_players_view` put the records at their true offset.
- **`g_game_results_valid` is a `byte` used as the whole object.** Nine call sites pass
  `&g_game_results_valid` to functions that read up to `+0xdc24` + 16 × 11 through it
  (`src/game_results_record_and_updates.cpp:1042` and `:1139` cast it to `s_address_table *`,
  `src/online_storage.cpp:477` to `s_grs_source const *`). DECOMPILING.md asks
  for no "reaching neighbouring globals by offsetting one global's address"
  (`docs/DECOMPILING.md:434`–`435`); here the neighbours are in fact fields of
  one object.
- **The same fields have different names in different files**: `+0x12b` is
  `g_game_results_has_teams`, `team_mode` and `s_grs_source::unknown012b[0]`; `+4` is `key`,
  `playlist_slot` and `results + 4` (which `online_round_report_results` passes to
  `matchmaking_hopper_get`; `0x195a40` stores that value at `+4`, `0x195aa2`, and
  passes the same value from the options, `0x195aa9`); the records are `players[16]`,
  `players`, `g_game_results_player_records.entries` (shifted) and `game_results_get_player_view()`; the team
  entries are `teams[16]`, `entries[16]`, `teams` and `g_game_results_teams`; the
  addresses are `s_address_table::entries`, `addresses[16]`, `machines` and
  `g_game_results_machines`.
- **Game results.** The postgame report reads the player records and counters
  through the results queries, and `online_result_upload_game_results` packs
  the same results through `s_grs_source` for upload as `application/x-halo2pcr`.
- **The 4-byte tail.** `s_grs_source` and `s_results_update_storage` end at
  `+0xdcd4`; retail clears to `+0xdcd8`, and nothing references
  `+0xdcd4`–`+0xdcd7`. Either a trailing field reached only through a pointer,
  or the type's size is rounded up by an 8-byte member; this document does not
  settle which.
- **Other unreferenced bytes**: `+3` and `+0x12c`–`+0x12f` have no absolute
  reference (`+0x380`–`+0x382` do have pointer readers, above).

## What the two drafts need

- **`0x195a40`** writes `+0`, `+4`, `+8`–`+0x12b`, `+0x130`–`+0x36f` (through
  the copies; `+0x370`–`+0x37f` are only cleared), the records' `+0`–`+0x9f`,
  the team entries and the addresses' `+7`–`+9`, and passes the base to
  `game_results_find_machine` and `game_results_add_machine` (`mov edx, 0x510cb0` at `0x195ba1`
  and `0x195bb6`). Its draft already uses these offsets on a `byte *results`
  parameter that retail does not have; with one object at `0x510cb0`, the
  parameter goes away.
- **`0x195ed0`** reads `+1` (`0x195ee0`) and `+0x370` (`0x195eed`). It writes
  `+0x12b` (`0x195f22`); the team entries' `+0` (`0x195f16`, in a loop from
  `mov esi, 0x511a74` at `0x195f01` to `0x511bf4` at `0x195f2d`) and their
  `+1` and `+2` word (in the player loop, `0x195fac`–`0x195fb5` and its
  unrolled copies such as `0x196039`–`0x196042`, and in the ranking loop,
  `0x1961f9` and `0x1962ae`); the records'
  `+1` and `+0x10`–`+0x9f` (from `mov edx, 0x511035` at `0x195f48`) and their
  `+0xa0` (`mov byte ptr [edx + 0x5110d4], al` at `0x1962ee`); counter 0 of
  every player, in a loop unrolled four times around `0x511f5e`
  (`+0xf44` + 0x36a; `0x195f40`, used at `0x195fbf` and `0x19604c`); and the
  addresses' `+7` and `+8` (`0x196300`–`0x19637a`). It pushes the base at
  `0x1962f6`. The live draft (`src/game_results_record_and_updates.cpp:916`) reaches all of
  these through the split names; the disabled second draft reaches them
  through `s_results_update_storage`.

## A possible binding

Unverified: it has not been compiled, and changing a matched function's
global into a field can change its code. The repo already uses `#define`d
names into a larger global (`include/game_results_snapshot.h:136`–`137`,
`include/globals.h:752`–`754`), and the checker verifies a global by its
`g_<address>` name (`docs/DECOMPILING.md`, "What a match means"), so the
object would be `g_game_results_valid`:

1. Give `s_grs_source` named fields for `+0`–`+3` (today `unknown0000[4]`),
   move it to a shared header, and add the tail, so that its size is 0xdcd8.
2. Define `s_grs_source g_game_results_valid;` once, and turn eleven of the other
   globals and two of the `#define`s into `#define`s of its fields: `g_game_results_final` → `+1`, `g_game_results_incomplete` → `+2`,
   `g_game_results_has_teams` → `unknown012b[0]`, `g_game_results_round_id_low` → `unknown0130`, `g_game_results_round_id_high` →
   `unknown0134`, `g_game_results_game_type` → `unknown0138.unknown44`, `g_game_results_variant_flags` →
   `unknown0138.unknown48`, `g_game_results_teams` → `teams`, `g_game_results_counters` →
   `statistics`, `g_game_results_events` → `events`, `g_game_results_machines` → `machines`;
   `g_game_results_began_at` and `g_game_results_ended_at` → `has_start_time` and `has_end_time`.
3. Retire `g_game_results_player_records`: its users reach the records through `players` (or
   `game_results_get_player_view()` rebased on it).
4. The dozen or so uses of `g_game_results_valid` as the valid byte (for example
   `src/game_results_queries.cpp:24`) become the `+0` field.

The types would need reconciling first:

- Same sizes, different element types: `s_game_results_team_entry` and
  `s_grs_entry_source` (0x18 bytes), `s_game_results_machine` and `s_grs_mac_source`
  (11), `s_game_results_counters` and `s_sta_source` (0x4040), and
  `s_game_results_event_words[1000]` and `s_block8ca0` (0x8ca0, `dword[0x2328]`).
- `g_game_results_began_at` and `g_game_results_ended_at` are `s_flagged_value`s (8 bytes, used as `.flag`
  and `.value`, for example `src/game_results_record_and_updates.cpp:921`), but `s_grs_source`
  splits each into a `byte` and a `long` (`has_start_time`/`start_time`,
  `has_end_time`/`end_time`); `s_grs_source` would take
  `s_flagged_value` there.
- `g_game_results_variant_flags` is a `dword`, but `s_vr_source::unknown48` is `byte[4]`
  (`src/packed_game_results.cpp:20`).

## Evidence

- A capstone scan of every inventory entry for absolute memory operands and
  immediates in `0x510c90`–`0x51e98f` found 389 references in 128 functions;
  210 of them, in 47 functions (41 `matched`), are inside
  `0x510cb0`–`0x51e987`. The rest are the globals at `0x510c90`–
  `0x510ca8` (of these, `0x510ca0`–`0x510ca2`, `0x510ca4` and `0x510ca8` are
  fields of `s_game_results`, ahead of the record; the others are separate) and
  `0x51e98c`. The
  scan script and its output are in the workspace (`analysis/blockrefs.py`,
  `analysis/refs_510cb0.txt`), not in the repo. Pointer accesses, such as
  `0x1c59a0`'s, are not in the count.
- `0x195a40` (retail): the clear at `0x195a44`–`0x195a50`; the copies with
  `ecx` = 0x4c (`0x195b3e`) and 0x41 (`0x195b56`); the string loop
  `0x195b10`–`0x195b25`; the record loop from `0x195b62`, with the 12-byte
  copy to `+2` (`0x195b85`–`0x195b98`) and the 0x24-dword copy to `+0x10`
  (`0x195b9b`–`0x195ba6`).
- `0x1c59a0` (`packed_grs_write`, matched) reads the source at `+0x380`–`+0x382`
  (`0x1c5a9f`, `0x1c5aab`, `0x1c5ab7`), `+0x384` (`0x1c5ac3`), `+0xf44`
  (`0x1c5b61`) and `+0x4f84` (`0x1c5b6d`).
- Repo sizes: `s_game_results_player_records` is asserted 0xa74 bytes
  (`include/globals.h:761`); `s_game_results_counters` is `s_game_results_counter all[0x2020]`
  (0x4040 bytes, `include/globals.h:741`); `s_game_results_event_words` is 9 dwords
  (`src/game_results_recording.cpp:11`–`14`); `s_game_results_machine` is 11 bytes
  (`include/game_results_snapshot.h:34`–`37`).
- Line numbers are at `7364a06c`.
