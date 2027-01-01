# Level scripts and cutscenes

A level's scripts can open doors, bring in enemies or start cutscenes. The map stores a tree of expressions.
A built-in call identifies its function by number. The interpreter (`hs`) keeps each script's unfinished calls
on a thread so it can sleep and resume.

## How it works

1. **The start of a map.** [`hs_scheduler_map_begin`](hs_script_execution.cpp) works out the global variables of the scenario, the level's
   main record, and tries to make a thread for each script that starts with the level, repeats without end or lies dormant
   until another script wakes it. On a distributed client, a machine that leaves the decisions to the host, the scheduler skips both steps.
2. **Each tick**, a step of the game's clock, [`hs_scheduler_update`](hs_scheduler.cpp) runs the threads whose time to wake has come.
   This happens after the actors have decided what to do and before objects move.
3. **One thread.** [`hs_thread_run`](hs_script_execution.cpp) runs the innermost unfinished call again and again until the script ends or
   sleeps. [`hs_thread_evaluate_expression`](hs_script_execution.cpp) reads a constant or variable at once.
   For a call it pushes a new frame.
4. **A built-in function.** Its number selects an entry of `g_hs_functions_table` in [hs_evaluation.cpp](hs_evaluation.cpp).
   Many built-ins gather their arguments with [`hs_evaluate_frame_collect_parameters`](hs_function_arguments.cpp),
   one on each visit. They return through [`hs_thread_return_value`](hs_evaluation.cpp).
5. **Waiting.** [`hs_evaluate_wait_for_condition`](hs_script_execution.cpp) tests a condition, by default once a second, and lets the
   thread sleep in between. One such condition is [`hs_volume_has_object`](hs_game_evaluators.cpp). It asks
   [`trigger_volume_contains_point`](trigger_volumes.cpp) whether an object's center is inside a box of the level.

Command scripts direct actors, one alone or several together. The AI creates their threads and runs them through
[`command_script_run_thread`](../ai/squads/command_scripts.cpp), so the scheduler passes them over.

### How does a script start a scene?

**A cutscene.** A level script could wait for a player to enter a trigger volume, then start a cutscene.
The map supplies that sequence. To follow the start in the interpreter, look for
`g_hs_functions_table[function_index]->evaluate` in [`hs_thread_run`](hs_script_execution.cpp).
[Slot 554](hs_evaluation.cpp) points to `g_hs_cutscene_begin_signature`.
Its evaluator [`hs_cutscene_begin`](hs_game_evaluators.cpp) takes no script arguments.
It calls [`cutscene_begin`](cutscene_begin_end.cpp) and returns to the script.

The game disables player control and AI speech, requests the black bars and, except on distributed clients,
marks projectiles for deletion.
[`cutscene_update`](cutscene_state.cpp) times the bars, titles and subtitle. [`cutscene_draw_overlay`](cutscene_draw.cpp)
draws them, checking subtitle preferences and hiding the bars while a screen is open or queued.
A separate call, [`hs_camera_set_control`](hs_game_evaluators.cpp), lets the script
move the camera through [`camera_scripting_on_director_update`](cutscene_camera_motion.cpp).
Slot 555 ends the cutscene.

**A named AI scene.** Slots 362 through 364 take one, two or three AI selections. For example,
[`hs_ai_start_pair_scene`](hs_game_evaluators.cpp) passes the name, command script and two selections
through `ai_scene_start` to [`ai_scene_try_start`](../ai/squads/ai_triggers_and_scenes.cpp).
It checks whether the scene can repeat, tests the first set of trigger conditions if present and picks
the highest scoring cast it finds. [`joint_command_script_start`](../ai/squads/command_scripts.cpp)
creates a shared thread. The first actor to accept the script runs it, but another actor can take over.

## Where to start

- [hs_script_execution.cpp](hs_script_execution.cpp) shows how a call sleeps and goes on. Begin at `hs_thread_run`.
- Find the built-in's slot in [`g_hs_functions_table`](hs_evaluation.cpp) (911 slots). For example, slot 32 points to
  `g_hs_volume_has_object_signature` in [hs_game_evaluators.cpp](hs_game_evaluators.cpp). Its evaluator is `hs_volume_has_object`.
  See [the subject index](../../include/scripts/hs_game_evaluators.h) and [the remaining declarations](../../include/scripts/hs_script_execution.h).
- [ai_script_commands.cpp](ai_script_commands.cpp) shows how scripts spawn squads and give orders. The squads themselves are in [ai/squads](../ai/squads/README.md).
- [trigger_volumes.cpp](trigger_volumes.cpp) shows how a box follows an object and what counts as inside.
- [cutscene_camera_motion.cpp](cutscene_camera_motion.cpp) shows the scripted camera. The other views are in [cameras](../cameras/README.md).
- A script can also have a unit replay recorded controls. A note explains [recorded animation](../../docs/notes/recorded_animation.md).

## The files

### Running scripts

| File | What it holds |
| --- | --- |
| [hs_scheduler.cpp](hs_scheduler.cpp) [.h](../../include/scripts/hs_scheduler.h) | Starts and stops scripts with each map and runs threads as they wake |
| [hs_script_execution.cpp](hs_script_execution.cpp) [.h](../../include/scripts/hs_script_execution.h) | Evaluates expressions, calls scenario scripts and saves unfinished work across waits |
| [hs_evaluation.cpp](hs_evaluation.cpp) [.h](../../include/scripts/hs_evaluation.h) | Maps function numbers to evaluators, converts and formats results and wakes sleeping threads |
| [hs_function_arguments.cpp](hs_function_arguments.cpp) | Collects arguments for a built-in function across successive visits to its call frame |
| [hs_game_evaluators.cpp](hs_game_evaluators.cpp) [.h](../../include/scripts/hs_game_evaluators.h) | Defines built-in signatures and passes script arguments to game functions |
| [hs_global_values.cpp](hs_global_values.cpp) [.h](../../include/scripts/hs_global_values.h) | Reads scenario globals and copies values between script slots and engine variables |
| [hs_cast_table.cpp](hs_cast_table.cpp) [.h](../../include/scripts/hs_cast_table.h) | Registers type conversions and turns object names and references into lists |
| [hs_scalar_casts.cpp](hs_scalar_casts.cpp) [.h](../../include/scripts/hs_scalar_casts.h) | Converts numbers, counts enumerations from one and treats zero and empty strings as true, except for negative real zero |
| [hs_node_disposal.cpp](hs_node_disposal.cpp) [.h](../../include/scripts/hs_node_disposal.h) | Frees the expression pool's bookkeeping and marks global values invalid at shutdown |

### Triggers and changes in the level

| File | What it holds |
| --- | --- |
| [trigger_volumes.cpp](trigger_volumes.cpp) [.h](../../include/scripts/trigger_volumes.h) | Places fixed and attached trigger boxes and finds objects inside them |
| [kill_volumes.cpp](kill_volumes.cpp) [.h](../../include/scripts/kill_volumes.h) | Resets kill volumes and tests at most one per object per tick, skipping disabled volumes |
| [scenario_value_interpolation.cpp](scenario_value_interpolation.cpp) [.h](../../include/scripts/scenario_value_interpolation.h) | Moves named values toward targets and uses linked values as inputs or multipliers |
| [hs_cutscene_flag_placement.cpp](hs_cutscene_flag_placement.cpp) | Moves objects to saved positions and turns objects and player views toward saved directions |
| [object_scripted_changes.cpp](object_scripted_changes.cpp) [.h](../../include/scripts/object_scripted_changes.h) | Joins objects at named attachment points, scales descendants and sets velocity along local axes |
| [hs_object_deletion.cpp](hs_object_deletion.cpp) | Requests deletion by type, skipping attached objects and those tied to players |
| [interpolator_globals.cpp](interpolator_globals.cpp) [.h](../../include/scripts/interpolator_globals.h) | Reserves and resets a level's 16 interpolators, values that change over time |

### Actors, units and vehicles

| File | What it holds |
| --- | --- |
| [ai_script_commands.cpp](ai_script_commands.cpp) [.h](../../include/scripts/ai_script_commands.h) | Spawns squads, changes sight and hearing, assigns orders and queues command scripts |
| [unit_script_functions.cpp](unit_script_functions.cpp) [.h](../../include/scripts/unit_script_functions.h) | Sets health and shields, stops movement, changes seats and plays scripted animations |
| [unit_script_queries.cpp](unit_script_queries.cpp) [.h](../../include/scripts/unit_script_queries.h) | Tests look direction against an angle and searches all weapon slots by type |
| [unit_rider_list.cpp](unit_rider_list.cpp) [.h](../../include/scripts/unit_rider_list.h) | Lists directly seated units in reverse child order |

### Object lists

| File | What it holds |
| --- | --- |
| [object_list_creation.cpp](object_list_creation.cpp) [.h](../../include/scripts/object_list_creation.h) | Creates empty lists and adds object references at the front |
| [script_object_list.cpp](script_object_list.cpp) [.h](../../include/scripts/script_object_list.h) | Finds the first object in a list and prepares the next lookup |
| [object_list_storage.cpp](object_list_storage.cpp) [.h](../../include/scripts/object_list_storage.h) | Allocates the pools of lists, counts surviving objects and frees lists that no script holds |
| [object_children_list.cpp](object_children_list.cpp) [.h](../../include/scripts/object_children_list.h) | Lists attached descendants, optionally selecting those with a given object definition |

### Cutscenes, cameras and text

| File | What it holds |
| --- | --- |
| [cutscene_begin_end.cpp](cutscene_begin_end.cpp) [.h](../../include/scripts/cutscene_begin_end.h) | Switches player control, AI speech, letterboxing and visual effects at cutscene boundaries |
| [cutscene_state.cpp](cutscene_state.cpp) [.h](../../include/scripts/cutscene_state.h) | Tracks playback and advances the letterbox bars, titles and subtitle each tick |
| [cutscene_camera_motion.cpp](cutscene_camera_motion.cpp) [.h](../../include/scripts/cutscene_camera_motion.h) | Moves the camera between points, along animations or through a unit's eyes |
| [camera_scripting_view.cpp](camera_scripting_view.cpp) [.h](../../include/scripts/camera_scripting_view.h) | Finds the first-person unit, reads an object's place and changes the camera's field of view |
| [cutscene_player_weapon.cpp](cutscene_player_weapon.cpp) | Attaches a new weapon chosen from player inventory, starting equipment or the object's weapons |
| [cutscene_draw.cpp](cutscene_draw.cpp) [.h](../../include/scripts/cutscene_draw.h) | Draws letterbox bars, fading titles and subtitles over the players' views |
| [display_text.cpp](display_text.cpp) [.h](../../include/scripts/display_text.h) | Fades the subtitle during its final second and a half |

### Records and declarations

| File | What it holds |
| --- | --- |
| [hs.h](../../include/scripts/hs.h) | Script value types, built-in signatures and evaluator function pointers |
| [cutscene_points.h](../../include/scripts/cutscene_points.h) | Cutscene flags store positions and directions. Camera points also specify how to follow objects |
| [hs_returned_value.h](../../include/scripts/hs_returned_value.h) | Fills the bytes that a built-in function leaves to chance in its result (PC version only) |
