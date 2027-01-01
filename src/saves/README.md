# Checkpoints, saved campaigns, profiles and settings

A checkpoint copies [the game state](../../docs/notes/saving_and_checkpoints.md#what-a-checkpoint-keeps)
into one of two files while a map is loaded. A revert restores it.
Quitting a solo campaign saves a copy alongside the player's profile. A variant is a set of multiplayer rules.

## How it works

### How a saved campaign is loaded

1. **The menu.** Resume in the campaign menu
   ([`c_campaign_options_list::handle_item`](../menus_and_screens/settings_and_options_screens.cpp)) calls
   [`game_state_profile_begin_header_read`](game_state_profile_file.cpp). It reads `auxilary.bin` (spelled that way) in the
   profile's folder and checks its signature.
   [`c_campaign_options_list::update_tree`](../menus_and_screens/settings_and_options_screens.cpp) takes the level and the difficulty
   from the header, sets `is_campaign_resume_requested` and opens the loading screen.
2. **The level.** When the map is ready, the loading bar is nearly full and the menu music has been silent
   long enough, that screen calls
   [`campaign_start_selected_map`](../menus_and_screens/ui_drawing_and_resources.cpp). The level starts like any other:
   [`main_change_map`](../maps/main_map_transitions.cpp) loads it, starts it and calls
   [`campaign_on_map_started`](campaign_startup.cpp).
3. **The check.** On a solo resume, this function passes the sole signed-in player's profile or `NONE` to
   [`game_state_load_from_profile`](game_state_memory.cpp). There [`game_state_header_fits_build`](game_state_memory.cpp) compares
   the version, the layout and the address of the saved block with the running game. The map, mode, tick rate, local player slots,
   difficulty and co-op setting must match
   ([`session_options_match`](../main/session_options.cpp)). [`structure_change`](../maps/scenario_structure_change.cpp) loads the
   part of the level that the save was made in.
4. **The state.** [`game_state_modules_call_before_load`](game_state_modules.cpp) takes the physics bodies out of the world and
   gets other parts of the game ready. The saved block replaces the fresh one.
   [`game_state_modules_call_after_load`](game_state_modules.cpp) rebuilds what the block does not hold and gives the players the
   present controllers and profiles.
5. **A checkpoint.** [`game_state_write_next_copy`](game_state_memory.cpp) saves the result at once.
   The game skips an incompatible save. Only the port requests a restart if the check leaves the wrong section loaded.

### How a revert works

The pause screen ([`pause_game_list_choose_revert`](../menus_and_screens/pause_game.cpp)), the countdown after a death
([`game_revert_countdown_update`](../main/game_loop.cpp)) or a script sets `main_globals.revert_pending`.
Unless a map change clears the request, the next frame calls
[`main_perform_revert`](../main/main_revert.cpp), which calls
[`game_state_restore_selected_save`](game_state_memory.cpp). It waits for a write that is still going on and repeats the checks.
The console reads between the callback passes and retries while the headers differ. A failed check before the read requests a level restart.
The port reads into memory of its own first and copies the state between the two passes. After five reads that fail or
bring another header it asks for the main menu.

### How a save is written

[`game_state_map_begin`](game_state_lifecycle.cpp) fills the header at the start of a map. An ordinary script request needs three safe
checks in a row in [`checkpoint_sequence_update`](checkpoint_sequence.cpp). Forced and cutscene saves skip them.
[`main_perform_checkpoint_save`](../main/main_requests.cpp) calls
`game_state_write_next_copy` if the game is running. It switches slots before writing.
[`game_state_cache_write`](game_state_cache.cpp) writes from borrowed texture memory if it can, so play goes on meanwhile.
When the player quits a solo campaign,
[`game_state_save_to_profile`](game_state_memory.cpp) tries to restore the selected checkpoint.
If the checks fail, it uses the current state.
It writes the result to `auxilary.bin` with a signature ([`signed_file_write_work`](saved_game_file_tasks.cpp)).

### Profiles and variants

The [file named `profile`](saved_game_storage.cpp) stores [`furthest_levels`](../../include/saves/player_profile_storage.h) by difficulty.
The [campaign menu](../menus_and_screens/profile_and_variant_screens.cpp) uses that progress to list levels.
See [where the port keeps the profile and its separate campaign save](../../port/docs/saves.md), and
[the records and their sizes](../../docs/notes/saving_and_checkpoints.md#reading-a-save).

[`saved_game_list_by_type`](saved_game_catalog.cpp) lists disk saves and, on request, built-in saves for the menus.
[`saved_game_file_read_async`](saved_game_file_reads.cpp) and [`saved_game_file_write_async`](saved_game_file_writes.cpp) queue the
disk work. A built-in read can copy from the cache at once.

## Where to start

- [game_state_memory.cpp](game_state_memory.cpp) shows the block and every way of saving and loading it.
- [game_state_module_callbacks.cpp](game_state_module_callbacks.cpp) shows what each part of the game does before and after.
- [checkpoint_sequence.cpp](checkpoint_sequence.cpp) shows what counts as a safe moment.
- [saved_game_file_tasks.cpp](saved_game_file_tasks.cpp) shows how files are signed, renamed and checked.
- [player_profile_storage.cpp](player_profile_storage.cpp) shows how a profile is made, read and stored.
- The note on [saving and checkpoints](../../docs/notes/saving_and_checkpoints.md) tells what a full disk does. See also [faults of
  the original game](../../docs/notes/original_faults.md#saving).
- [menus_and_screens](../menus_and_screens/README.md) has the menus, [game_rules](../game_rules/README.md) the rules in a variant.

## The files

### The running game, checkpoints and the saved campaign

| File | What it holds |
| --- | --- |
| [game_state_memory.cpp](game_state_memory.cpp) [.h](../../include/saves/game_state_memory.h) | Allocates the game state and saves and loads it: checkpoints, campaigns and core files (raw copies) |
| [game_state_cache.cpp](game_state_cache.cpp) [.h](../../include/saves/game_state_cache.h) | Manages two checkpoint files and borrows texture memory for background writes |
| [game_state_lifecycle.cpp](game_state_lifecycle.cpp) [.h](../../include/saves/game_state_lifecycle.h) | Fills the header for a new map and selects the older slot when the fifth quick revert countdown starts |
| [game_state_modules.cpp](game_state_modules.cpp) [.h](../../include/saves/game_state_modules.h) | Calls two ranges of the callback table before and after a load |
| [game_state_module_callbacks.cpp](game_state_module_callbacks.cpp) [.h](../../include/saves/game_state_module_callbacks.h) | What each part of the game does before and after a save or load |
| [game_state_read_back.h](../../include/saves/game_state_read_back.h) | Reads a whole save before it replaces the running game (PC version only) |
| [checkpoint_sequence.cpp](checkpoint_sequence.cpp) [.h](../../include/saves/checkpoint_sequence.h) | Waits for safe checkpoints and applies the rules for forced and cutscene saves |
| [campaign_startup.cpp](campaign_startup.cpp) [.h](../../include/saves/campaign_startup.h) | Notes the level in the profiles once a map has started and loads a saved campaign |
| [game_state_profile_file.cpp](game_state_profile_file.cpp) [.h](../../include/saves/game_state_profile_file.h) | Reserves space and requests signed reads and writes of a profile's campaign state |
| [version_compatibility.cpp](version_compatibility.cpp) [.h](../../include/saves/version_compatibility.h) | Checks map and saved state versions and supplies saved game paths |

### Player profiles and console preferences

| File | What it holds |
| --- | --- |
| [player_profile_storage.cpp](player_profile_storage.cpp) [.h](../../include/saves/player_profile_storage.h) | Creates, finds, checks and saves player profiles and supplies guest defaults |
| [player_profile_invert_look.cpp](player_profile_invert_look.cpp) | Sets vertical look inversion for the first local player and requests a save |
| [saved_game_profile_writer.cpp](saved_game_profile_writer.cpp) [.h](../../include/saves/saved_game_profile_writer.h) | Copies profile settings into a single or grouped save request |
| [saved_preferences.cpp](saved_preferences.cpp) [.h](../../include/saves/saved_preferences.h) | Loads and checks console preferences, restores defaults and saves changed settings |
| [content_signature.cpp](content_signature.cpp) | Finishes the signature calculation for writing and checking console preferences |

### Multiplayer variants on disk

| File | What it holds |
| --- | --- |
| [game_variant_creation.cpp](game_variant_creation.cpp) [.h](../../include/saves/game_variant_creation.h) | Creates a named variant from defaults and attempts deletion if saving fails |
| [saved_game_variant_types.cpp](saved_game_variant_types.cpp) [.h](../../include/saves/saved_game_variant_types.h) | Maps seven game type defaults to file types and back |
| [saved_game_variant_writer.cpp](saved_game_variant_writer.cpp) [.h](../../include/saves/saved_game_variant_writer.h) | Copies a variant into a request and has it written |
| [saved_game_variant_task.cpp](saved_game_variant_task.cpp) [.h](../../include/saves/saved_game_variant_task.h) | Validates variants before queuing writes and substitutes default rules for invalid settings |

### The list of saves and their names

| File | What it holds |
| --- | --- |
| [saved_game_storage.cpp](saved_game_storage.cpp) [.h](../../include/saves/saved_game_storage.h) | Starts scans, waits for writes and supplies filenames, type labels and variant images |
| [saved_game_catalog.cpp](saved_game_catalog.cpp) [.h](../../include/saves/saved_game_catalog.h) | Lists saves, allocates disk slots, builds matchmaking presets and loads or saves variants |
| [saved_game_cache_allocation.cpp](saved_game_cache_allocation.cpp) [.h](../../include/saves/saved_game_cache_allocation.h) | Allocates the catalog, advances its generation and requests a disk scan |
| [saved_game_directory_scan.cpp](saved_game_directory_scan.cpp) [.h](../../include/saves/saved_game_directory_scan.h) | Identifies saves by file name and collects their directories and display names |
| [saved_game_locations.cpp](saved_game_locations.cpp) [.h](../../include/saves/saved_game_locations.h) | Preserves signed-in profile locations and renews file indices when the cache returns |
| [saved_game_profile_references.cpp](saved_game_profile_references.cpp) [.h](../../include/saves/saved_game_profile_references.h) | Takes a profile out of the list of those that are signed in |
| [saved_game_storage_lifecycle.cpp](saved_game_storage_lifecycle.cpp) [.h](../../include/saves/saved_game_storage_lifecycle.h) | Drops labels on unload, resets menu built-ins and waits for idle storage at shutdown |
| [saved_game_storage_blocks.cpp](saved_game_storage_blocks.cpp) [.h](../../include/saves/saved_game_storage_blocks.h) | Estimates save sizes in 16 KiB blocks and checks the free space |
| [saved_game_file_names.cpp](saved_game_file_names.cpp) [.h](../../include/saves/saved_game_file_names.h) | Checks display names, handles translated prefixes and gives file sizes. For disk names see [`saved_game_type_get_storage_name`](saved_game_storage.cpp) |
| [saved_game_localized_names.cpp](saved_game_localized_names.cpp) [.h](../../include/saves/saved_game_localized_names.h) | Looks up translated save type labels and the default profile name |

### File tasks and progress screens

| File | What it holds |
| --- | --- |
| [saved_game_file_reads.cpp](saved_game_file_reads.cpp) [.h](../../include/saves/saved_game_file_reads.h) | Copies built-in saves from memory and queues disk reads with signature checks |
| [saved_game_file_writes.cpp](saved_game_file_writes.cpp) [.h](../../include/saves/saved_game_file_writes.h) | Chooses a direct write or locks the shared buffer for a rename |
| [saved_game_file_tasks.cpp](saved_game_file_tasks.cpp) [.h](../../include/saves/saved_game_file_tasks.h) | Reads and writes signed files and copies campaign state during profile renames |
| [saved_game_file_lock.cpp](saved_game_file_lock.cpp) [.h](../../include/saves/saved_game_file_lock.h) | Waits for the rename lock, updates sound and records the owning thread |
| [saved_game_progress.cpp](saved_game_progress.cpp) [.h](../../include/saves/saved_game_progress.h) | Shows progress for single saves or batches and releases finished requests |
| [saved_game_request_release.cpp](saved_game_request_release.cpp) [.h](../../include/saves/saved_game_request_release.h) | Returns request memory and reduces the count that delays map loading |
