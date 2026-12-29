# Saving and checkpoints

The game keeps everything that a checkpoint has to bring back in one block of memory. A checkpoint
writes this block to a file on the disk. After a death the game reads the block back in. The script
of a level usually asks the game to wait for a safe moment to save. When a player quits a solo
campaign, the game saves the last checkpoint in the player's profile, or the current state if
there is no usable checkpoint.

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
thing that stands in the way. The save needs three good answers in a row, about a third of a second
apart (`k_checkpoint_check_interval_seconds`). One bad answer starts the count again.

| What holds the checkpoint back | Function |
| --- | --- |
| The last checkpoint is no more than 10 seconds old | `checkpoint_cooldown_is_active` |
| An enemy threatens a player | [`ai_find_actor_threatening_player`](../../src/ai/ai.cpp) |
| A projectile exists, anywhere | [`projectile_find_first`](../../src/weapons/projectiles.cpp) |
| The fuse of an item burns | [`items_find_detonating`](../../src/weapons/items.cpp) |
| An effect with a danger radius reaches a player | [`effects_any_near_player`](../../src/effects/effect_instances.cpp) |
| Any active unit throws a grenade, strikes or is still falling dead | [`units_find_attacking_or_dying`](../../src/characters/unit_object_type.cpp) |
| A player is in the air or outside the level | [`players_find_ungrounded_unit`](../../src/players/player_lifecycle.cpp) |
| A player's shield is empty and has not begun to fill | `players_find_shield_depleted_unit`, same file |
| A player is dead, or the countdown after a death runs | `any_player_dead`, `is_reverting` |
| A vehicle within 10 units of a player on foot moves at 1 unit per second or more | [`vehicle_find_moving_near_player`](../../src/vehicles/vehicles.cpp) |
| A wreck within 10 units of a player is about to go up | `vehicle_find_wreck_pending_damage`, same file |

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
  5 seconds.

For combat alone, [`checkpoint_is_combat_clear`](../../src/saves/checkpoint_sequence.cpp) checks
projectiles, burning fuses, dangerous effects, attacking or dying units and enemy threats.
It leaves the pending request alone.

A script can test `checkpoint_can_save` with `hs_checkpoint_can_save`. An AI trigger
can make the same test with `_condition_can_save` in
[ai_triggers_and_scenes.cpp](../../src/ai/squads/ai_triggers_and_scenes.cpp).

## From the request to the file

1. The third good answer comes. [`checkpoint_restore_player_vitality`](../../src/saves/checkpoint_sequence.cpp)
   heals the body of every hurt player, but not the shield. The save therefore holds a healthy player,
   and so does the game that goes on. A forced save skips the safety checks. A save made
   while a cutscene plays skips the healing too.
2. [`main_request_checkpoint_save`](../../src/main/main_requests.cpp) sets `main_globals.save_map`. In a campaign
   it requests the save sound if there is one and shows the message that the game is being saved.
   Outside a playing cutscene, the sequence then starts the 10-second wait for the next ordinary save.
3. `main_has_pending_request` sees the request and stops the remaining ticks of this frame. The world
   stands still until the state is copied.
4. The next frame begins in [`main_loop_run_frame`](../../src/main/main_loop_frame.cpp), which calls
   `main_perform_checkpoint_save` and, through it,
   [`game_state_write_next_copy`](../../src/saves/game_state_memory.cpp).
5. Four callbacks get the state ready. One of them takes the bodies of the objects out of the physics
   world. The list is `g_game_state_module_callback_table` in
   [game_state_module_callbacks.cpp](../../src/saves/game_state_module_callbacks.cpp).
6. [`game_state_cache_write`](../../src/saves/game_state_cache.cpp) copies the block into memory that it borrows
   from the texture cache. The file is written from there while play goes on. If the cache has nothing
   to lend, the game waits for the disk and keeps only the sound going.
7. A fifth callback puts the bodies back, and the message changes to "saved".
8. `slot_valid` records whether the write was complete. For a background write this can
   happen after the message. If the game had to wait, it happened in step 6.

The block is `k_game_state_size` bytes long, 8 KB short of 4 MB. Each part of the game takes its piece
at startup with `game_state_reserve_block`, always in the same order. The save holds pointers into
itself, so it fits only a game with the same version, the same pieces and the same address
(`game_state_header_fits_build`). Its header, `s_saved_state_header`, also names the map, the game options and
the part of the level that was loaded.

## The two checkpoint copies

These copies serve only the loaded map. The [saved campaign](#going-on-another-day) has its own file.
The checkpoint files are `savegame0.bin` and `savegame1.bin` on drive `n` ([where the port
keeps them](../../port/docs/saves.md)). Each checkpoint goes into the slot opposite the
one now selected. The game selects the new slot even if the write fails. A failed write
leaves the other copy whole, but the next death starts the level again.

After a death the game takes the selected copy, usually the newer one. While both slots
have been used and neither has been retired, `game_state_count_quick_reverts` in
[game_state_lifecycle.cpp](../../src/saves/game_state_lifecycle.cpp) counts each countdown
that begins less than 8 seconds of play after the save. The fifth in a row retires the
newer copy and selects the older one until the next checkpoint. So
a checkpoint made just before certain death does not hold the player for good. A death after 8 seconds
or more, or a new checkpoint, starts the count again.

A new map forgets both copies (`game_state_map_begin`, same file).

## What a death does

`players_update_dead_flags` in [player_interaction.cpp](../../src/players/player_interaction.cpp)
records whether any player is dead and whether all players are dead. In a campaign
[`game_revert_countdown_update`](../../src/main/game_loop.cpp) checks both flags each tick.
In a distributed game the host runs the countdown.

- When every player is dead, a countdown of 5 seconds begins (`k_game_revert_countdown_seconds`).
- In cooperative play one death is enough on the highest difficulty or with the modifier
  `_campaign_modifier_no_cooperative_respawn` (`game_allows_cooperative_respawn`).
  Otherwise the game waits for a chance to bring the dead player back beside a teammate
  (`players_update_respawn_countdown` in
  [player_lifecycle.cpp](../../src/players/player_lifecycle.cpp)).
- At zero the game sets `main_globals.revert_pending`. The next frame goes back.

[`main_perform_revert`](../../src/main/main_revert.cpp) calls `game_state_restore_selected_save`. That function
waits for a write that is still going on. It checks that the copy was written whole and fits, loads the
right part of the level and reads the block over the running game. Callbacks then rebuild what the
block does not hold, such as the physics bodies, the sounds and the cameras. A request that waited for
a safe moment is dropped.

If there is no selected copy or a check before the read fails, the game sets
`main_globals.reset_map` and starts the level again. A failed read is a different case.
The console checks only the header after the read. The [port](../../include/saves/game_state_read_back.h)
reads into a separate buffer and requires the whole block and a matching header.
After five failed attempts it requests the main menu.

"Revert" on the pause screen sets the same request without the countdown
(`pause_game_list_choose_revert` in [pause_game.cpp](../../src/menus_and_screens/pause_game.cpp)).

A script can let the player leave a cutscene early with `hs_cutscene_allow_revert`.
The confirm button then requests a return to the last checkpoint. If the script also
calls `hs_cutscene_require_revert_check`, a pending change to the next level blocks
the return (`main_start_player_revert` in [main_requests.cpp](../../src/main/main_requests.cpp)).
The script can ask
whether this tick is the one just loaded (`hs_game_is_at_loaded_tick`) and leave the scene out.

## Going on another day

When a player quits a solo campaign, [`main_perform_quit`](../../src/main/main_quit_and_bsp_switch.cpp)
calls [`game_state_save_to_profile`](../../src/saves/game_state_memory.cpp). It first goes
back to the last checkpoint, so whatever came after it is lost. Without a usable checkpoint it keeps
the game as it stands. Then it writes the whole block to `auxilary.bin` (spelled that way) in the folder
of the player's profile. A campaign for two is not kept. Its players go back to the lobby.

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
tries to reserve the full size of the campaign file with `game_state_profile_reserve_file`
in [game_state_profile_file.cpp](../../src/saves/game_state_profile_file.cpp). A failed attempt
leaves any earlier reservation in place. Solo play needs a reservation.

## Profiles and game variants

Each profile and each set of multiplayer rules has a folder of its own on the disk. Its data is one
small file, named by its kind (`saved_game_type_get_storage_name` in
[saved_game_storage.cpp](../../src/saves/saved_game_storage.cpp)), with a signature at the end. A variant's folder
also has a picture for the console's own menu. A profile's also has the saved campaign.

- A profile (`s_player_profile`, 480 bytes) has the controls, the looks, the furthest level at each
  difficulty and the hints already shown. On finishing a level with a map ID,
  [`game_finish`](../../src/game_rules/progress_on_game_finish.cpp) raises the stored ID
  for that difficulty if the new one is higher and requests a profile save.
- A variant (`s_game_variant`, 304 bytes) has the rules of a multiplayer game. On loading, every
  setting must lie in its range. If one does not, `game_variant_validate_or_reset` in
  [game_variant_validation.cpp](../../src/game_rules/game_variant_validation.cpp) puts the standard Slayer rules in place
  of the whole set.
- A new name means a new folder. The worker copies the saved campaign if it can open it,
  tries to delete the old folder and only then writes the main file
  ([saved_game_file_tasks.cpp](../../src/saves/saved_game_file_tasks.cpp)).
  See [how the port protects a save during a rename](../../port/runtime/docs/saves.md#saved-games).

## When the disk is full or a file is broken

| What fails | What the player sees |
| --- | --- |
| A new profile or variant does not fit | A dialog that says so, by the code in `e_saved_game_error` ([saved_game_storage.h](../../include/saves/saved_game_storage.h)) |
| A profile cannot be read | The menu offers to delete it ([profile_selection_callbacks.cpp](../../src/menus_and_screens/profile_selection_callbacks.cpp)) |
| No room for the campaign file | A dialog at the choice of the level. Solo play does not start |
| The saved campaign has a wrong signature | A dialog in the campaign menu instead of the level |
| A checkpoint is not written in full | Nothing. The message still says "saved", and the next death starts the level again |

For failures that the game does not report, see
[Faults of the original game](original_faults.md#saving).
