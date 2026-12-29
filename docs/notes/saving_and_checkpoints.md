# Saving and checkpoints

The game keeps everything that a checkpoint has to bring back in one block of memory. A checkpoint
writes this block to a file on the disk. After a death the game reads the block back in. The script
of a level asks for a checkpoint, and the game then waits for a safe moment. A solo campaign goes
into the player's profile when the player quits, as a copy of the last checkpoint.

## Asking for one

Only the scripts of a level ask. No clock saves by itself. A request raises the stage of a small
sequence, which [`checkpoint_sequence_update`](../../src/saves/checkpoint_sequence.cpp) moves on once a tick.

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

An awake enemy counts as a threat within 4 units of a player. It also counts within 15 units if it
sees the player that it is after. Some weapons raise the 15 units to their own range plus 5. An enemy
that has lost sight of a player counts within 12 units for 3 seconds, or for 5 if it is after that
player. Some kinds of enemy count only within the 4 units (`is_close_range_threat`).

A script can ask the same question with `hs_checkpoint_can_save`, and a condition of a level's
characters can too (`_condition_can_save` in
[ai_triggers_and_scenes.cpp](../../src/ai/squads/ai_triggers_and_scenes.cpp)).

## From the request to the file

1. The third good answer comes. [`checkpoint_restore_player_vitality`](../../src/saves/checkpoint_sequence.cpp)
   heals the body of every hurt player, but not the shield. The save therefore holds a healthy player,
   and so does the game that goes on. The 10 seconds until the next checkpoint begin. A forced save
   does all this without the answers. A save during a cutscene leaves this step out.
2. [`main_request_checkpoint_save`](../../src/main/main_requests.cpp) sets `main_globals.save_map`. In a campaign
   it plays a sound and shows the message that the game is being saved.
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
8. When the write ends, `slot_valid` records whether every byte arrived.

The block is `k_game_state_size` bytes long, 8 KB short of 4 MB. Each part of the game takes its piece
at startup with `game_state_reserve_block`, always in the same order. The save holds pointers into
itself, so it fits only a game with the same version, the same pieces and the same address
(`game_state_header_fits_build`). Its header, `s_saved_state_header`, also names the map, the game options and
the part of the level that was loaded.

## The two copies

There are two files, `savegame0.bin` and `savegame1.bin`. Each checkpoint goes into the one that was
not used last. A failed write leaves the other copy whole, but the game does not turn to it: the next
death starts the level again.

After a death the game takes the newer copy. The older one is there for one case. Each time the
countdown after a death begins less than 8 seconds of play after the save,
`game_state_count_quick_reverts` in [game_state_lifecycle.cpp](../../src/saves/game_state_lifecycle.cpp) counts
one. The fifth in a row gives up the newer copy, and the older one serves until the next checkpoint. So
a checkpoint made just before certain death does not hold the player for good. A death after 8 seconds
or more, or a new checkpoint, starts the count again.

A new map forgets both copies (`game_state_map_begin`, same file).

## What a death does

`players_update_dead_flags` in [player_interaction.cpp](../../src/players/player_interaction.cpp) keeps two notes: that
some player is dead, and that every player is. In a campaign
[`game_revert_countdown_update`](../../src/main/game_loop.cpp) looks at them each tick.

- When every player is dead, a countdown of 5 seconds begins (`k_game_revert_countdown_seconds`).
- With two players one death is enough if nobody may come back. That is so on the highest
  difficulty and under one campaign modifier (`game_allows_cooperative_respawn`). Otherwise the dead
  player returns beside the living one (`players_update_respawn_countdown` in
  [player_lifecycle.cpp](../../src/players/player_lifecycle.cpp)).
- At zero the game sets `main_globals.revert_pending`. The next frame goes back.

[`main_perform_revert`](../../src/main/main_revert.cpp) calls `game_state_restore_selected_save`. That function
waits for a write that is still going on. It checks that the copy was written whole and fits, loads the
right part of the level and reads the block over the running game. Callbacks then rebuild what the
block does not hold, such as the physics bodies, the sounds and the cameras. A request that waited for
a safe moment is dropped.

Without a usable copy it sets `main_globals.reset_map`, and the level starts from its beginning.

"Revert" on the pause screen sets the same request without the countdown
(`pause_game_list_choose_revert` in [pause_game.cpp](../../src/menus_and_screens/pause_game.cpp)).

Leaving a cutscene early is the same step back. If the script has allowed it
(`hs_cutscene_allow_revert`), the confirm button goes back to the last checkpoint. The script can ask
whether this tick is the one just loaded (`hs_game_is_at_loaded_tick`) and leave the scene out.

## Going on another day

A checkpoint file is good only while its map is loaded. When a player quits a solo campaign,
[`main_perform_quit`](../../src/main/main_quit_and_bsp_switch.cpp) calls `game_state_save_to_profile`. It first goes
back to the last checkpoint, so whatever came after it is lost. Without a usable checkpoint it keeps
the game as it stands. Then it writes the whole block to `auxilary.bin` (spelled that way) in the folder
of the player's profile. A campaign for two is not kept. Its players go back to the lobby.

The profile notes that it has a saved campaign, and the campaign menu then offers to resume it
(`c_campaign_options_list` in
[settings_and_options_screens.cpp](../../src/menus_and_screens/settings_and_options_screens.cpp)). The menu reads the file once to
check its signature and to learn the level and difficulty. When that level has started,
[`campaign_on_map_started`](../../src/saves/campaign_startup.cpp) calls `game_state_load_from_profile`. It lays the
saved block over the fresh level and writes a checkpoint of it at once.

Choosing a level for solo play reserves the full size of this file
(`game_state_profile_reserve_file` in
[game_state_profile_file.cpp](../../src/saves/game_state_profile_file.cpp)). A full disk shows itself there, before
the player has anything to lose.

## Profiles and game variants

Each profile and each set of multiplayer rules has a folder of its own on the disk. Its data is one
small file, named by its kind (`saved_game_type_get_storage_name` in
[saved_game_storage.cpp](../../src/saves/saved_game_storage.cpp)), with a signature at the end. A variant's folder
also has a picture for the console's own menu. A profile's also has the saved campaign.

- A profile (`s_player_profile`, 480 bytes) has the controls, the looks, the furthest level at each
  difficulty and the hints already shown. Finishing a level raises the furthest level and asks for a
  save (`game_finish` in [progress_on_game_finish.cpp](../../src/game_rules/progress_on_game_finish.cpp)).
- A variant (`s_game_variant`, 304 bytes) has the rules of a multiplayer game. On loading, every
  setting must lie in its range. If one does not, `game_variant_validate_or_reset` in
  [game_variant_validation.cpp](../../src/game_rules/game_variant_validation.cpp) puts the standard Slayer rules in place
  of the whole set.
- A new name means a new folder: the worker copies the saved campaign into it, deletes the old folder
  and only then writes the main file ([saved_game_file_tasks.cpp](../../src/saves/saved_game_file_tasks.cpp)).

## When the disk is full or a file is broken

| What fails | What the player sees |
| --- | --- |
| A new profile or variant does not fit | A dialog that says so, by the code in `e_saved_game_error` ([saved_game_storage.h](../../include/saves/saved_game_storage.h)) |
| A profile cannot be read | The menu offers to delete it ([profile_selection_callbacks.cpp](../../src/menus_and_screens/profile_selection_callbacks.cpp)) |
| No room for the campaign file | A dialog at the choice of the level. Solo play does not start |
| The saved campaign has a wrong signature | A dialog in the campaign menu instead of the level |
| A checkpoint is not written in full | Nothing. The message still says "saved", and the next death starts the level again |

The write of a campaign leaves its header blank until the rest is on the disk. A write that was cut
off cannot pass for a good one. The cases that go wrong without a word stand in
[Faults of the original game](original_faults.md#saving).
