# Startup, the frame loop and the tick

One loop runs the whole program, from the first loading screen to the end, menus included. A frame is one pass through this loop. A
tick is one step of the game's clock. By default [`game_options_set_defaults`](game_options_defaults.cpp) sets the tick rate to half
the display refresh rate, giving 30 ticks per second at 60 Hz or 25 at 50 Hz. A frame can run several ticks or none.
A [map](../maps/README.md) holds a level or the main menu. Only one section of a level is loaded at a time.
The code calls a section a structure BSP.

## How it works

1. **Start.** [`program_run`](program_lifecycle.cpp) reserves the memory, and [`program_initialize`](program_lifecycle.cpp) opens the
   caches and devices. [`main_loop_run_until_exit`](main_run_and_shut_down.cpp) calls [`game_start_subsystems`](game_startup.cpp),
   which goes through [`g_game_subsystem_callback_table`](game_subsystem_callbacks.cpp). Each of its 68 rows has the functions of one
   subsystem for the start and end of the program, a map and a section. Some rows also list functions to call when the set of
   visible or active areas changes.
2. **Requests.** [`main_loop_run_frame`](main_loop_frame.cpp) runs one frame. It begins with what has been asked for, mostly by flags
   in `main_globals`: another map, going back to a checkpoint, a restart, another section, a checkpoint, leaving for the menu. See
   [main_requests.cpp](main_requests.cpp), [main_revert.cpp](main_revert.cpp),
   [main_quit_and_bsp_switch.cpp](main_quit_and_bsp_switch.cpp) and [maps](../maps/README.md).
3. **Background work.** The frame reads the gamepads, refreshes the list of saved games if requested and advances any map copy.
   If the main loop is suspended, the frame ends here.
4. **Time.** [`main_time_advance_frame`](main_frame_timing.cpp) measures the frame in refreshes of the display. Menus and network come
   next. If the simulation is running, [`game_time_compute_frame_ticks`](game_time.cpp) turns the time into whole ticks.
   It normally carries the fraction into the next frame. A pause, a limit that cuts the tick count or a client using its entire
   queue of updates clears the fraction. At normal speed a frame runs two ticks at most, except in cutscenes and when a client
   takes ticks from its queue.
5. **Ticks.** [`game_loop_run_ticks`](game_loop.cpp) calls [`game_loop_tick`](game_loop.cpp) for each one. It stops early when
   [`main_has_pending_request`](main_requests.cpp) finds a pending request or a wait for textures or geometry. A tick gets its
   input from the [simulation](../network/simulation/README.md). If the tick is marked as running, `game_loop_tick_update`
   updates players, AI, rules, [scripts](../scripts/README.md#how-it-works) and objects, calls [`physlib_world_step`](../physics/physlib_world_step.cpp), then updates objects again and advances effects.
   It then checks for a change of round, a revert or the end of the game and updates each player's view.
   [Clients send controls and the host distributes updates](../network/simulation/README.md#how-it-works). Only a running tick advances the game clock.
6. **The picture.** [`game_loop_frame_update`](game_loop.cpp) moves trails, marks and other effects once per frame. After the cameras,
   [`render_draw_and_present_frame`](../rendering/render_frame_views.cpp) draws the frame and
   [`sound_system_update`](../sound/sound_playback.cpp) updates the sound.
7. **The end.** Quitting to the menu loads its map, and the loop goes on. A request to exit the program ends the loop.
   The game unloads the current map and shuts down the subsystems in reverse order.
   [`program_dispose`](program_lifecycle.cpp) closes the devices.

### A map starts and stops

[`main_start_loaded_map`](../maps/main_map_transitions.cpp) calls [`game_map_begin`](game_map_begin.cpp), which applies the game
options and runs the subsystems' functions for a new map. [`game_bsp_begin`](game_bsp_begin.cpp) does the same for a section.
[`game_bsp_end`](game_bsp_end.cpp) and [`game_map_end`](game_map_end.cpp) go through the table backward.

## Where to start

- [main_loop_frame.cpp](main_loop_frame.cpp) shows a whole frame in one function.
- [game_loop.cpp](game_loop.cpp) shows the order of a tick. See also [the object tick](../../docs/notes/object_tick.md).
- [game_subsystem_callbacks.cpp](game_subsystem_callbacks.cpp) shows every subsystem in the order in which they start.
- [game_time.cpp](game_time.cpp) shows how slow motion, a pause and network updates change the number of ticks.
- [main_requests.cpp](main_requests.cpp) shows how to ask for a save, which [saves](../saves/README.md) then writes.
- [game_option_records.h](../../include/main/game_option_records.h) shows all that a new game is started with.
- The note on [player input and unit actions](../../docs/notes/actions.md) follows a button press into a tick.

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
