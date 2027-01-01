# Startup, the frame loop and the tick

A **frame** is one pass through [`main_loop_run_frame`](main_loop_frame.cpp). A **tick** is one step of the game world.
A frame can run several ticks or none.
[`game_options_set_defaults`](game_options_defaults.cpp) sets the tick rate to half the display refresh rate.
It assumes a 60 Hz display if the rate is zero or negative.
At 60 Hz one tick lasts 1/30 second at normal speed. At 50 Hz it lasts 1/25. Follow a solo campaign frame with one running tick.

<a id="how-it-works"></a>
## From input to the picture

1. **Requests.** Before input, `main_loop_run_frame` checks for a [map change](../maps/README.md), a [return to a checkpoint](main_revert.cpp) or a [section switch](main_quit_and_bsp_switch.cpp).
2. **Controls.** [`input_update_all`](../players/input_gamepads.cpp) reads gamepads. [`input_apply_layouts`](../players/input_gamepad_mapping.cpp) maps buttons to actions.
   The frame checks for saves to list. `cache_copy_advance` can advance a [map copy](../maps/README.md#how-it-works). A suspended loop stops here.
3. **Time.** [`main_time_advance_frame`](main_frame_timing.cpp) measures time in display refreshes.
   After `window_manager_update` and `simulation_update`, [`game_time_compute_frame_ticks`](game_time.cpp) counts whole ticks.
   [`player_control_submit_local_actions`](../players/player_control_action_submission.cpp) submits [player actions](../players/README.md#how-does-a-players-jump-work) once per frame.
4. **Ticks.** In [game_loop.cpp](game_loop.cpp), `game_loop_run_ticks` calls `game_loop_tick` for each tick due.
   `simulation_get_next_tick_update` collects [stored controls](../network/simulation/README.md#from-a-frame-to-a-tick-in-solo-play).
   `simulation_apply_tick_update` applies changes to machines and players.

Only a running tick enters `game_loop_tick_update`. Some calls here do work only in multiplayer.

| What happens | Calls in order |
| --- | --- |
| Bring players into play and apply their controls. Use their facing angles to advance the campaign's random seed. | `players_update_spawns_and_actions`, `game_random_seed_stir` |
| Give [AI characters](../ai/README.md) their turns. Advance recorded movements and timers for repeating sounds. | `ai_run_tick`, `recorded_animation_update`, `sound_update_cooldowns` |
| Check multiplayer rules, update results and run [level scripts](../scripts/README.md#how-it-works). | `game_engine_tick_gameplay`, `game_results_update`, `hs_scheduler_update` |
| Choose active areas and update awake objects there, moving platforms first. | `game_clusters_update`, [`objects_run_tick_updates`](../objects/object_lifecycle.cpp) |
| Move the bodies and copy their motion back to the objects. | [`physlib_world_step`](../physics/physlib_world_step.cpp), `objects_update_after_physics` |
| Run delayed updates, fire pending shots and free marked objects. Process impacts. | `objects_finish_tick`, `impacts_update` |
| Advance effects and lights. Check for a change of round. | `effects_advance_tick`, `lights_advance_tick`, `game_engine_update_round_transitions` |
| Check pickups and section changes. Update team relations. | `players_late_update`, `game_allegiances_update` |
| Check for a return to a checkpoint, the end of play or a save. | `game_revert_countdown_update`, `game_finish_countdown_update`, `checkpoint_sequence_update` |
| Update cutscenes, the animation cache and penalties for killing teammates. | `cutscene_update`, `animation_cache_update`, `player_betrayal_limits_update` |
| Update arms and weapons, camera effects and the on-screen display. | `first_person_users_tick_all`, `camera_effects_update`, `hud_tick_all_players` |
| Start any requested waits for textures or geometry. | `resource_loading_start_requested_waits` |

`game_loop_tick_end` calls `simulation_distribute_tick_update`. Only a running tick advances the game clock.
[`main_has_pending_request`](main_requests.cpp) can stop the next tick for a request or a loading wait.

### Back in the frame

1. **After all ticks.** Back in [`main_loop_run_frame`](main_loop_frame.cpp), `network_send_frame_updates` sends pending
   messages if the network is running. `game_loop_frame_update` advances effects such as trails.
2. **Camera.** [`camera_modes_update`](../cameras/camera_modes.cpp) chooses the view.
   [`camera_observer_update_all`](../maps/resource_requests.cpp) moves the camera. `rumble_advance_gamepad_effects` updates rumble.
3. **Picture and sound.** [`render_draw_and_present_frame`](../rendering/render_frame_views.cpp) draws the [views](../rendering/README.md#how-it-works).
   After `main_time_wait_for_vblank` it calls [`back_buffer_swap`](../rendering/render_device.cpp) to show the picture unless still waiting for textures or geometry.
   [`sound_system_update`](../sound/sound_playback.cpp) follows.

At normal speed a frame runs at most two ticks, except in cutscenes or when a client takes ticks from its queue.
The clock carries any fraction into the next frame. A pause, a limit that cuts the tick count or a client using its whole queue clears the fraction.

### What lasts across ticks

- **[A shot](../objects/README.md#one-projectile-from-creation-to-removal).** `object_new_from_placement` creates it. `projectile_advance_flight` moves it. `object_request_deletion` marks it for removal.
- **A character's choice.** `actor_behavior_run_decision_step` follows a tree of choices. A fighter under pressure may break off [to take cover](../ai/behaviors/README.md#how-an-enemy-decides-to-take-cover).
- **[Memory](../memory/README.md).** The game reserves object storage at startup. Maps can share a budget for menus and other systems. Each map gets space for its own data.
- **The level.** The camera [reads ahead](../maps/README.md#loading-as-you-walk) within a section. A player can trigger a switch for the next frame. Meanwhile the game can copy the next level to disk.

## Startup and shutdown

[`program_run`](program_lifecycle.cpp) reserves memory. `program_initialize` opens caches and devices.
[`main_loop_run_until_exit`](main_run_and_shut_down.cpp) calls [`game_start_subsystems`](game_startup.cpp).
It starts subsystems in the order of the 68 rows in [`g_game_subsystem_callback_table`](game_subsystem_callbacks.cpp).
Some rows also handle changes in visible or active areas. Quitting to the menu loads its map.
On exit the loop unloads the map and stops subsystems in reverse order. `program_dispose` closes the devices.

### A map starts and stops

[`main_start_loaded_map`](../maps/main_map_transitions.cpp) calls [`game_map_begin`](game_map_begin.cpp), which applies the game
options and runs the subsystems' functions for a new map. [`game_bsp_begin`](game_bsp_begin.cpp) clears the cluster masks,
selects the section and runs the subsystems' functions for it.
[`game_bsp_end`](game_bsp_end.cpp) and [`game_map_end`](game_map_end.cpp) go through the table backward.

## Where to start

- Follow [the object tick](../../docs/notes/object_tick.md) or [player input and unit actions](../../docs/notes/actions.md).
- [game_time.cpp](game_time.cpp) shows how slow motion, a pause and network updates change the number of ticks.
- [main_requests.cpp](main_requests.cpp) shows how to ask for a save, which [saves](../saves/README.md) then writes.
- [game_option_records.h](../../include/main/game_option_records.h) shows all that a new game is started with.

## The files

### The frame and the tick

| File | What it holds |
| --- | --- |
| [main_loop_frame.cpp](main_loop_frame.cpp) [.h](../../include/main/main_loop_frame.h) | Handles requests, input and loading before deciding whether to update and draw |
| [game_loop.cpp](game_loop.cpp) [.h](../../include/main/game_loop.h) | Runs ticks, tracks visible and active areas (clusters) and counts down to a revert or the end |
| [game_loop_status.cpp](game_loop_status.cpp) [.h](../../include/main/game_loop_status.h) | Reports whether the current game is running, including the main menu |
| [main_frame_timing.cpp](main_frame_timing.cpp) [.h](../../include/main/main_frame_timing.h) | Measures frame duration and schedules buffer swaps against the display refresh clock |
| [game_time.cpp](game_time.cpp) [.h](../../include/main/game_time.h) | Turns real time into whole ticks and can run the game slower or faster |
| [game_time_conversion.cpp](game_time_conversion.cpp) [.h](../../include/main/game_time_conversion.h) | Rounds seconds to whole ticks at the current tick rate |

### Requests between ticks

| File | What it holds |
| --- | --- |
| [main_requests.cpp](main_requests.cpp) [.h](../../include/main/main_requests.h) | Takes requests to save or switch sections, restarts the map and plays the intro |
| [main_revert.cpp](main_revert.cpp) [.h](../../include/main/main_revert.h) | Cancels a section switch and passes sound options to the checkpoint restore |
| [main_quit_and_bsp_switch.cpp](main_quit_and_bsp_switch.cpp) [.h](../../include/main/main_quit_and_bsp_switch.h) | Switches map sections or starts saves before returning to the menus |

### Program startup and shutdown

| File | What it holds |
| --- | --- |
| [program_lifecycle.cpp](program_lifecycle.cpp) [.h](../../include/main/program_lifecycle.h) | Reserves memory, starts devices and caches, runs the main loop and releases resources |
| [main_run_and_shut_down.cpp](main_run_and_shut_down.cpp) [.h](../../include/main/main_run_and_shut_down.h) | Runs frames until exit, then stops subsystems in reverse order |
| [game_startup.cpp](game_startup.cpp) [.h](../../include/main/game_startup.h) | Reserves the current game record in saved state and calls subsystem initializers in order |
| [game_subsystem_callbacks.cpp](game_subsystem_callbacks.cpp) [.h](../../include/main/game_subsystem_callbacks.h) | Lists what each subsystem runs for the program, a map or a section |
| [globals.cpp](globals.cpp) [.h](../../include/main/globals.h) | Defines shared state, object type and multiplayer engine tables, map paths and constants |
| [xbox_image_launch.cpp](xbox_image_launch.cpp) [.h](../../include/main/xbox_image_launch.h) | Finishes background work and launches disc programs or the Xbox dashboard |

### Starting and stopping a map or section

| File | What it holds |
| --- | --- |
| [game_options_defaults.cpp](game_options_defaults.cpp) [.h](../../include/main/game_options_defaults.h) | Sets the length of a tick and other defaults and seeds the random numbers |
| [session_options.cpp](session_options.cpp) [.h](../../include/main/session_options.h) | Validates options, tells whether two sets mean the same game and assigns controllers |
| [game_map_begin.cpp](game_map_begin.cpp) [.h](../../include/main/game_map_begin.h) | Applies options and calls subsystem map callbacks before marking the map active |
| [game_bsp_begin.cpp](game_bsp_begin.cpp) [.h](../../include/main/game_bsp_begin.h) | Clears the masks of visible areas and calls the subsystems' functions for a section |
| [game_bsp_end.cpp](game_bsp_end.cpp) [.h](../../include/main/game_bsp_end.h) | Calls the subsystems' functions for the end of a section, in reverse order |
| [game_map_end.cpp](game_map_end.cpp) [.h](../../include/main/game_map_end.h) | Stops play, calls map callbacks in reverse order and marks the map inactive |

### Records and declarations

| File | What it holds |
| --- | --- |
| [main_globals.h](../../include/main/main_globals.h) | Pending saves, restores, map resets, structure changes and exit requests |
| [game_option_records.h](../../include/main/game_option_records.h) | Game options, machine and player rosters, and equipment carried between campaign levels |
| [vertical_blank_counts.h](../../include/main/vertical_blank_counts.h) | Display refresh counts now and at the last detected buffer swap |
| [game_time_step.h](../../include/main/game_time_step.h) | Reads the duration of one game tick in seconds |
| [game_time_delay.h](../../include/main/game_time_delay.h) | Returns the number of the tick that comes after a delay in seconds |
