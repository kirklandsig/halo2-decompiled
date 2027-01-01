# Saving and checkpoints

The game writes [one block of memory](#what-a-checkpoint-keeps) to disk for each checkpoint.
After a death the game reads it back. A level script usually asks the game to wait for a safe moment to save.
On quitting a solo campaign, the game saves the last checkpoint beside the player's profile.
Without a usable checkpoint it saves the current state.

## Reading a save

Close the game. Read a copy of the [port's files](../../port/docs/saves.md) in little-endian order.
Offsets start at zero. For the first three files, [check the 20 bytes](../../port/runtime/docs/saves.md#checking-a-copy)
just after the record. Checkpoints have no signature.

| Example path under the drives' folder | Record bytes | Usual file bytes |
| --- | ---: | ---: |
| `u/00000001/profile` | [Profile](#profiles-and-game-variants), 480 | 500 |
| `u/00000002/slayer` | [Variant](#profiles-and-game-variants), 304 | 324 |
| `u/00000001/auxilary.bin` | [Solo campaign](#going-on-another-day), `0x3fe000` | `0x3fe014` |
| `n/savegame0.bin` or `n/savegame1.bin` | [Checkpoint](#the-two-checkpoint-copies), `0x3fe000` | `0x40b000` |

Try [reading the game type in C](#read-a-game-type-in-c) or [finding a player's position](#where-the-player-stands).

## What a checkpoint keeps

A checkpoint and a saved campaign start with the same [`s_saved_state_header`](../../include/saves/game_state_memory.h).
Its `0x1288` bytes count toward `k_game_state_size`. The map name starts at 8 (up to 256 bytes).
The [menu](../../include/menus_and_screens/settings_and_options_screens.h) reads a 32-bit map ID at `0x148`
and a 16-bit difficulty at `0x25a` (0 to 3, Easy through Legendary). The current map section is at `0x1248`.

To find what else comes back, look for `game_state_reserve_block` and `g_game_state_allocator` at startup.

| What survives | Where it gets space |
| --- | --- |
| Game clock and random seeds | [`game_time_globals_allocate`](../../src/main/game_time.cpp) and [`random_initialize`](../../src/base/math/random_numbers.cpp) |
| Players and objects, including the units they control | [`players_allocate_state`](../../src/players/player_lifecycle.cpp) and [`objects_system_create`](../../src/objects/object_lifecycle.cpp) |
| AI actors | [`actor_storage_initialize`](../../src/ai/ai.cpp) |
| Script threads, including unfinished calls, and global values | [`hs_scheduler_init`](../../src/scripts/hs_scheduler.cpp) |

[`game_state_header_fits_build`](../../src/saves/game_state_memory.cpp) checks the version, a CRC of
allocation sizes and the base address. It also checks the map path and session options.
The CRC checks the layout. It cannot detect damage to a player's data.
On a revert the game loads the matching section and [rebuilds the physics bodies](#what-a-death-does).
Outside a cutscene, the [checkpoint sequence](#from-the-request-to-the-file) heals injured players
before saving. Their shields keep their current charge.

### Where the player stands

Never dereference a saved pointer. For a 32-bit address inside the block, subtract `base_address` at offset 4
to get a file offset. Check that the whole record fits inside the block before reading it.

1. Look for [`s_record_pool`](../../include/base/data_array.h) headers named `players` and `object`.
   Check `DATA_ARRAY_SIGNATURE` at `0x2c`, slot size and capacity (16 players, 2,048 objects).
   Convert the `data` and `bitmap` pointers at `0x44` and `0x48` to offsets. Check both ranges.
2. Walk occupied player slots using the bitmap. Each [player](../../include/players/player_datum.h)
   takes `0x21c` bytes. Read `name` at `0x44` and `unit_index` at `0x2c`. A value of `NONE` means no unit.
3. The low 16 bits of `unit_index` select a 12-byte [object header](../../include/objects/object_datum.h).
   Check the slot is in use and its `identifier` matches the high 16 bits. Convert its `object` pointer
   at offset 8. The three floats at `0x64` in that object give its position. If `parent_index` differs
   from `NONE`, they are [relative to the parent node](object_positions.md#position-in-play).

## Asking for one

Only level scripts start the checkpoint sequence. No clock starts it. A request sets the
stage of the sequence, which [`checkpoint_sequence_update`](../../src/saves/checkpoint_sequence.cpp)
checks once a tick. [Resuming a saved campaign](#going-on-another-day) writes a checkpoint directly.

| Stage | Asked for by | What happens |
| --- | --- | --- |
| `_checkpoint_stage_timed` | `hs_checkpoint_request` | Waits for a safe moment and gives up after 8 seconds (`k_checkpoint_timeout_seconds`) |
| `_checkpoint_stage_wait_until_safe` | `hs_checkpoint_wait_until_safe` | Waits as long as it takes |
| `_checkpoint_stage_forced` | `hs_checkpoint_force` | Saves at once, safe or not, but not during a cutscene |
| `_checkpoint_stage_cutscene` | `hs_checkpoint_request_during_cutscene` | Saves at once, also during a cutscene |

The script functions stand in [hs_game_evaluators.cpp](../../src/scripts/hs_game_evaluators.cpp). A higher
stage takes the place of a lower one. A request at the same stage or a lower one changes nothing,
not even the time at which the wait began. `hs_checkpoint_cancel` drops the request.

During a cutscene the first three stages stand still, but the 8 seconds go on.
When a forced or cutscene request comes up for a save, the countdown after a death
cancels it if the countdown is running.

## What "safe" means

[`checkpoint_can_save`](../../src/saves/checkpoint_sequence.cpp) goes through this list and stops at the first
thing that stands in the way. Before [copying the game state](#what-a-checkpoint-keeps), an ordinary save
needs three good answers in a row, about a third of a second apart (`k_checkpoint_check_interval_seconds`).
One bad answer starts the count again.

| What holds the checkpoint back | Function |
| --- | --- |
| The sequence asked for a save outside a cutscene at most 10 seconds ago | `checkpoint_cooldown_is_active` |
| An enemy threatens a player | [`ai_find_actor_threatening_player`](../../src/ai/ai.cpp) |
| A projectile exists, anywhere | [`projectile_find_first`](../../src/weapons/projectiles.cpp) |
| An active item's fuse has time left, even if paused | [`items_find_detonating`](../../src/weapons/items.cpp) |
| A running effect's danger sphere at a third-person marker touches or overlaps a player's bounds | [`effects_any_near_player`](../../src/effects/effect_instances.cpp) |
| Any active unit throws a grenade, strikes or is still falling dead | [`units_find_attacking_or_dying`](../../src/characters/unit_object_type.cpp) |
| A player is in the air or outside the level | [`players_find_ungrounded_unit`](../../src/players/player_lifecycle.cpp) |
| A player's unit still has the `shield_depleted` flag | `players_find_shield_depleted_unit`, same file |
| A player is dead, or the countdown after a death runs | `any_player_dead`, `is_reverting` |
| A vehicle less than 10 units from a player on foot moves at 1 unit per second or more | [`vehicle_find_moving_near_player`](../../src/vehicles/vehicles.cpp) |
| A wreck less than 10 units from a player has a damage region with a delay still running | `vehicle_find_wreck_pending_damage`, same file |

For a rider inside the level, being in the air counts only if the vehicle allows a fall to
hurt its riders. The wreck check skips the player's own parent vehicle. A death animation
counts on the ground as well as in the air, until it freezes or holds the final pose.

For some enemies (`is_close_range_threat`), a distance above 4 units in the enemy's
record of the player rules out the threat. The game then checks the current distance.
An awake enemy counts as a threat in any of these cases.

- The player is less than 4 units away.
- The player is the enemy's target, perceived (`_prop_perceived`) or just lost
  (`_prop_just_lost`), and less than 15 units away. Some weapons raise this limit to
  their maximum firing range plus 5.
- The player is less than 12 units away and in neither of those two states, with a
  sighting less than 3 seconds ago. For a target the enemy remembers (`_prop_remembered`)
  or is reacquiring after regaining sight (`_prop_being_reacquired`), the limit is
  5 seconds. This test counts a missing sighting time as tick -1.

For combat alone, [`checkpoint_is_combat_clear`](../../src/saves/checkpoint_sequence.cpp) checks
projectiles, item fuses with time left, dangerous effects, attacking or dying units and
enemy threats.
It leaves the pending request alone.

A script can test `checkpoint_can_save` with `hs_checkpoint_can_save`. An AI trigger
can make the same test with `_condition_can_save` in
[ai_triggers_and_scenes.cpp](../../src/ai/squads/ai_triggers_and_scenes.cpp).

## From the request to the file

1. The third good answer comes. [`checkpoint_restore_player_vitality`](../../src/saves/checkpoint_sequence.cpp)
   sets body vitality to 1 and clears body stun for each player whose vitality is below 1.
   Shields stay as they were. The save and the running game keep the change.
   A forced save skips the safety checks. A save made
   while a cutscene plays skips the healing too.
2. [`main_request_checkpoint_save`](../../src/main/main_requests.cpp) sets `main_globals.save_map`. In a campaign
   it requests the save sound if there is one and shows the message that the game is being saved.
   Outside a playing cutscene, the sequence then starts the 10-second wait for the next ordinary save.
3. `main_has_pending_request` sees the request and stops the remaining ticks of this frame. The world
   stands still until the state is copied.
4. The next frame begins in [`main_loop_run_frame`](../../src/main/main_loop_frame.cpp), which calls
   [`main_perform_checkpoint_save`](../../src/main/main_requests.cpp) and, through it,
   [`game_state_write_next_copy`](../../src/saves/game_state_memory.cpp).
5. Four callbacks get the state ready. The first, [`physlib_before_save_or_load`](../../src/saves/game_state_module_callbacks.cpp),
   tries to detach the objects' physics bodies and clears the impact records.
   See `g_game_state_module_callback_table` in the same file for the order.
6. [`game_state_cache_write`](../../src/saves/game_state_cache.cpp) copies the block into memory that it borrows
   from the texture cache. The file is written from there while play goes on. If the cache has nothing
   to lend, the game waits for the disk and keeps only the sound going.
7. A fifth callback, `physlib_after_save_or_load`, rebuilds the bodies. The impact records stay empty.
   The message changes to "saved".
8. `slot_valid` records whether the write was complete. For a background write this can
   happen after the message. If the game had to wait, it happened in step 6.

## The two checkpoint copies

[The cache](../../src/saves/game_state_cache.cpp) reserves more [space](#reading-a-save) than it writes.
The selected slot and validity flags live outside the files. File size cannot tell you which copy to trust.
Each checkpoint goes into the opposite slot. The game selects it even if the write fails.
A failure leaves the other copy whole, but the next death starts the level again.

After a death the game takes the selected copy, usually the newer one. While both slots
have been used and neither has been retired, `game_state_count_quick_reverts` in
[game_state_lifecycle.cpp](../../src/saves/game_state_lifecycle.cpp) counts each countdown
that begins less than 8 seconds of play after the save. The fifth in a row retires the
newer copy and selects the older one so the player can escape a fatal checkpoint.
A death after 8 seconds or more, or a new checkpoint, starts the count again.

A new map forgets both copies (`game_state_map_begin`, same file).

## What a death does

`players_update_dead_flags` in [player_interaction.cpp](../../src/players/player_interaction.cpp)
records whether any player is dead and whether all players are dead. In a campaign
[`game_revert_countdown_update`](../../src/main/game_loop.cpp) checks one of the two flags each tick.
In a distributed game the host runs the countdown.

- When every player is dead, a countdown of 5 seconds begins (`k_game_revert_countdown_seconds`).
- In cooperative play one death is enough on the highest difficulty or with the modifier
  `_campaign_modifier_no_cooperative_respawn` (`game_allows_cooperative_respawn`).
  Otherwise the game waits for a chance to bring the dead player back beside a teammate
  (`players_update_respawn_countdown` in
  [player_lifecycle.cpp](../../src/players/player_lifecycle.cpp)).
- At zero the game sets `main_globals.revert_pending`. The next frame goes back.

[`main_perform_revert`](../../src/main/main_revert.cpp) calls
[`game_state_restore_selected_save`](../../src/saves/game_state_memory.cpp). That function
waits for a write that is still going on. It checks that the copy was written whole and fits, loads the
right part of the level and reads the block over the running game.
[Load callbacks](../../src/saves/game_state_module_callbacks.cpp) restore the physics bodies, sounds and cameras.
The game drops any request still waiting for a safe moment.

If there is no selected copy or a check before the read fails, the game sets
`main_globals.reset_map` and starts the level again. A failed read is a different case.
The console checks only the header after the read. The [port](../../include/saves/game_state_read_back.h)
reads into a separate buffer and requires the whole block and a matching header.
After five failed attempts it requests the main menu.

"Revert" on the pause screen sets the same request without the countdown
(`pause_game_list_choose_revert` in [pause_game.cpp](../../src/menus_and_screens/pause_game.cpp)).

A script can [start a cutscene](../../src/scripts/README.md#how-does-a-script-start-a-scene)
and let the player leave early with `hs_cutscene_allow_revert`.
The confirm button then requests a return to the last checkpoint. If the script also
calls `hs_cutscene_require_revert_check`, a pending change to the next level blocks
the return (`main_start_player_revert` in [main_requests.cpp](../../src/main/main_requests.cpp)).
The script can test `hs_game_is_at_loaded_tick` to skip the scene on the tick just loaded.

## Going on another day

When a player quits a solo campaign, [`main_perform_quit`](../../src/main/main_quit_and_bsp_switch.cpp)
calls [`game_state_save_to_profile`](../../src/saves/game_state_memory.cpp). It first goes
back to the last checkpoint, so whatever came after it is lost. Without a usable checkpoint it keeps
the game as it stands. Then it writes the whole block to `auxilary.bin` (spelled that way) in the folder
of the player's profile. In cooperative play the players return to the lobby.
Each profile keeps level progress only. An earlier solo save stays in place.

On Xbox, [`signed_file_write_work`](../../src/saves/saved_game_file_tasks.cpp) overwrites the campaign file.
It blanks the header, writes the body, fills in the header and writes the signature last.
A power cut can cost the player the old save. The game rejects a mismatched signature.

[The port](../../port/runtime/docs/saves.md#saved-games) normally flushes a separate file to disk before
replacing the old one. It can finish the replacement after a restart. If space runs short it can
still overwrite the old file and lose it on interruption.

Once the profile marks the campaign as saved, the campaign menu offers to resume it.
The menu checks the file's signature and reads the level and difficulty. When the level
starts, [`campaign_on_map_started`](../../src/saves/campaign_startup.cpp) calls
`game_state_load_from_profile`, which loads the saved state and writes a checkpoint of
it at once. [How a saved campaign is loaded](../../src/saves/README.md#how-a-saved-campaign-is-loaded)
follows the rest of the sequence from the menu to that checkpoint.

When the player chooses a level, [the menu](../../src/menus_and_screens/profile_and_variant_screens.cpp)
tries to reserve the full campaign file only for a lone signed-in player with a stored profile.
It calls `game_state_profile_reserve_file` in [game_state_profile_file.cpp](../../src/saves/game_state_profile_file.cpp).
A failed attempt leaves any earlier reservation in place. Solo play needs a reservation.

## Profiles and game variants

Each has its own folder. [`saved_game_type_get_storage_name`](../../src/saves/saved_game_storage.cpp)
lists the [seven playable types](../../src/saves/saved_game_variant_types.cpp) (`slayer`, `oddball`, `juggernaut`,
`koth`, `ctf`, `assault` and `territories`) and two unused types (`race` and `headhunter`).
Read the name inside each [record](#reading-a-save) as UTF-16LE. Stop at zero or 32 code units.

- [`s_player_profile`](../../include/saves/player_profile_storage.h) holds appearance, hints and a name at offset 8.
  `last_campaign_level` at `0x5c` records the last map chosen or started.
  Read the [state header](#what-a-checkpoint-keeps) for Resume.
  At `0xfc`, bit 0 of [`controller_flags`](../../include/menus_and_screens/screen_widgets.h) inverts vertical look.
  Three bytes at `0x100` give the [button layout](../../include/menus_and_screens/settings_menu_rows.h),
  [stick layout](../../include/players/gamepad_preferences.h) and sensitivity (1 to 10).
  At `0xec`, `furthest_levels` holds four signed 32-bit map IDs in
  [difficulty order](../../include/main/game_loop.h) (Easy, Normal, Heroic, Legendary). `NONE` is -1.
  At level end [`game_finish`](../../src/game_rules/progress_on_game_finish.cpp) raises the stored ID
  for that difficulty if the new one is higher and requests a profile save.
- [`s_game_variant`](../../include/game_rules/game_variant_validation.h) has the name at 4, `engine_type`
  at `0x44` and `score_limit` at `0x50`. The folder also holds a menu picture.
  [`game_variant_load`](../../src/saves/saved_game_catalog.cpp) checks a copy and reports failure for invalid rules.
  On saving, [`game_variant_validate_or_reset`](../../src/game_rules/game_variant_validation.cpp)
  replaces invalid rules with Slayer defaults.
- A new name means a new folder. The worker copies the saved campaign if it can open it,
  tries to delete the old folder and only then writes the main file
  ([saved_game_file_tasks.cpp](../../src/saves/saved_game_file_tasks.cpp)).
  See [how the port protects a save during a rename](../../port/runtime/docs/saves.md#saved-games).

### Read a game type in C

The [header](../../include/saves/saved_game_variant_types.h) numbers files, defaults and engines separately.
Slayer is file type 1 and engine 2. Create `build/` in the repository root if needed.
Save this example as `build/variant.c`. It reads the engine from a made-up record.

```c
#include <stdint.h>
#include <string.h>
#include "saved_game_variant_types.h"

int main(void) {
    uint8_t data[k_game_variant_size] = {[0x44] = 2};
    int32_t engine;
    memcpy(&engine, data + k_game_variant_engine_offset, sizeof engine);
    return engine != _match_engine_slayer;
}
```

From the repository root on x86-64 Linux, run
`clang -std=c11 -Wno-ignored-attributes -Iinclude/saves build/variant.c -o build/variant`.
Run `build/variant` and expect exit status 0.

## When the disk is full or a file is broken

| What fails | What the player sees |
| --- | --- |
| A new profile or variant does not fit | A dialog that says so, by the code in `e_saved_game_error` ([saved_game_storage.h](../../include/saves/saved_game_storage.h)) |
| A profile cannot be read | The menu offers to delete it ([profile_selection_callbacks.cpp](../../src/menus_and_screens/profile_selection_callbacks.cpp)) |
| No room for the campaign file | A dialog at the choice of the level. Solo play stops unless the menu already reserved space |
| The saved campaign has a wrong signature | A dialog in the campaign menu instead of the level |
| A checkpoint is not written in full | Nothing. The message still says "saved", and the next death starts the level again |

For failures that the game does not report, see
[Faults of the original game](original_faults.md#saving).
