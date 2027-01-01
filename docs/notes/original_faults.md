# Faults of the original game

This page lists faults of the shipped game by system. Each entry describes what goes
wrong and points to the code that causes it.

The build that matches the console keeps these faults. [The port](../../port/README.md)
mends a few, mostly because they can stop the game or give different results with another
compiler, and keeps the others so it plays as the original game did. Look for "mended
in the port" or the section on another compiler below. Most fixes use a macro from
[port_differences.h](../../include/base/port_differences.h) in the file named in the entry.

In each table the entries with the largest effect come first. A tick is one step of the game's
world. By default the game runs 30 ticks a second at 60 Hz or 25 at 50 Hz.
Where an entry depends on a setting of a weapon, a character or a level, the code
shows what the setting does, not which of the shipped ones use it.

## Weapons and damage

| What goes wrong | When, and why | Where |
| --- | --- | --- |
| A charged shot with a release delay never fires | Letting go starts the delay (`release_time`), and nothing happens when it is over (`_trigger_timed_release`). The trigger stays dead until a reset. Striking or even trying to put the weapon away resets it | `weapon_tick`, `weapon_trigger_fire_charged_shot` in [weapons.cpp](../../src/weapons/weapons.cpp) |
| A weapon that should explode when its charge is held too long also explodes when the player lets go in time | When local fire is allowed and there is no release delay, letting go of a full charge sets the trigger's timer to zero. The next line takes zero for "held too long" | `weapon_tick` in [weapons.cpp](../../src/weapons/weapons.cpp) |
| A weapon set to more than one shot per tick can fire one extra shot per firing tick | The barrel counts the full rate as extra shots, then adds the shot already due. See [how the barrel spends ammunition](weapons.md#paying-for-the-shot) | `weapon_barrel_shot_is_due` in [weapon_holder.cpp](../../src/weapons/weapon_holder.cpp), `weapon_barrel_take_shot` in [weapons.cpp](../../src/weapons/weapons.cpp) |
| In a crash the riders and the breakable parts of the struck vehicle can take the wrong share of the damage | The damage that one moving object does to another leaves the place of the hit at zero. How far a rider sits from the hit, and which breakable parts face it, is then measured from the zero point of the level | `physlib_collision_apply_transferred_damage` in [impact_damage_events.cpp](../../src/weapons/impact_damage_events.cpp), `damage_propagate_to_riders` in [damage.cpp](../../src/weapons/damage.cpp) |
| A lunge at a flying biped can go too high or too low | The game measures eye height from the attacker's origin and target height from the zero point of the level. The aim is right only where the attacker stands at height zero | `biped_build_movement_input` in [bipeds.cpp](../../src/characters/bipeds.cpp) |
| A grenade is gone although nothing was thrown | The count goes down before the grenade is made. When the game cannot make another object, or finds no room for the grenade as it leaves the hand, nobody gives it back | `unit_action_create_held_grenade`, `unit_action_release_grenade` in [unit_actions.cpp](../../src/characters/unit_actions.cpp) |
| A lunge can almost stop just before it arrives | When the body moves sideways, backward or hardly at all, the braking code leaves the velocity in units per tick. The caller expects units per second. At 30 ticks per second the speed is a thirtieth of what it should be | `biped_lunge_step` in [biped_lunge_and_ragdoll.cpp](../../src/characters/biped_lunge_and_ragdoll.cpp) |

## Players and vehicles

| What goes wrong | When, and why | Where |
| --- | --- | --- |
| In a campaign for two, the partner loses the body in the middle of a level | One player crosses into the next part of a level while the other rides a vehicle that finds no room there. The game takes the partner's unit away at once, then goes on to ask that missing unit to get out. Mended in the port | `player_relocate_on_bsp_switch`, `player_teleport_near_target` in [player_relocation.cpp](../../src/players/player_relocation.cpp) |
| With look centering on, the view can pull itself level while the player looks down and moves forward or backward on foot. Looking up by at least 0.0001 radians in a frame stops the pull | The test for "the player is not moving the stick" has no lower limit, so any movement downward passes it. The pull also stops while the game helps with the aim | `player_control_build_action` in [player_control_action_builder.cpp](../../src/players/player_control_action_builder.cpp) |
| A limp body that gets up is not moved to where there is room for it | The code that looks for a clear spot and turns the body asks whether it was limp just after clearing that mark, so it never runs | `biped_exit_ragdoll` in [bipeds.cpp](../../src/characters/bipeds.cpp) |
| A limp body caught in a wall can be pulled out with its limbs in the wrong places | Each limb is placed by its joint. The joint's place on one of the two bodies is used for both, until the physics pulls the joint together | `physlib_constraint_pivots_get` in [physlib_components.cpp](../../src/physics/physlib_components.cpp), `biped_ragdoll_place_body` in [bipeds.cpp](../../src/characters/bipeds.cpp) |
| A body that should stay stunned for several seconds can get up almost at once | The game caps the stun at 255 ticks. If the stun makes the body fall, the game then adds up to nearly half the stun time at random. The count wraps to zero at 256 ticks | `biped_start_stun` in [bipeds.cpp](../../src/characters/bipeds.cpp) |
| When a script shakes the view, it moves to and fro along one line, not freely | The three angles of the shake share one random number, and so do the three offsets. The angles use the third draw and the offsets use the sixth. The shake of an ordinary hit is free | `camera_effects_apply_motion` in [camera_effects.cpp](../../src/effects/camera_effects.cpp) |
| On the way downhill the pace changes all at once where the ground gets steep | Uphill the wanted speed changes little by little between two slopes. Downhill the first slope is compared twice, so the full change comes at once | `character_physics_compute_walking_velocity` in [character_physics_walking.cpp](../../src/characters/character_physics_walking.cpp) |
| A weapon that lies on a lift can jump a long way when another lift is removed | The last lift of the list takes the free place and finds the removed lift's last position there. What lies on it is moved by the distance between the two | `object_carrier_list_erase` in [object_carrier_list.cpp](../../src/objects/object_carrier_list.cpp), `platform_update_motion` in [moving_platforms.cpp](../../src/objects/moving_platforms.cpp) |

## Characters controlled by the game

| What goes wrong | When, and why | Where |
| --- | --- | --- |
| A squad that should follow a player follows the last one in the list with a unit, however far away | Two or more players. The search for the nearest never lowers its limit after a find. The center of the squad, from which it measures, is wrong too: the sum of all places times the number of units | `squad_select_target_areas`, `squad_update_statistics` in [squad_management.cpp](../../src/ai/squads/squad_management.cpp) |
| A squad that should move on when all players stand in a marked place waits forever | The test for "all players" starts as "no", and no player can turn it into "yes" | `ai_trigger_has_players_inside` in [ai_triggers_and_scenes.cpp](../../src/ai/squads/ai_triggers_and_scenes.cpp) |
| Characters never dive away from somebody who has just died or strikes beside them, as they do from a grenade | The game records the unit but leaves the character's reference to it at zero. The missing reference blocks the dive, and the next update drops the danger | `actor_consider_unit_hazard` in [prop_tracking_and_hazards.cpp](../../src/ai/prop_tracking_and_hazards.cpp) |
| A character that dives backward out of danger goes the wrong way | For a dive to the left or right the body first turns so that the dive leads to the safe side. For a dive backward it turns its face there, not its back | `actor_try_dive_animation` in [actor_behavior_evasion.cpp](../../src/ai/behaviors/actor_behavior_evasion.cpp) |
| Characters misjudge which places near a grenade that lies still are safe | The distance to a danger that does not move is compared with the square of its radius. Above a radius of 1 unit too many places count as unsafe: with 3 units, all less than 5.5 units away. Below 1 unit too few do | `firing_position_apply_common_scores` in [firing_position_scoring.cpp](../../src/ai/fighting_places/firing_position_scoring.cpp) |
| A character that should avoid an enemy or a danger can choose a route right past it | The game can measure distance to the danger at the end of a segment instead of at the closest point. On moving objects it can also convert the coordinates twice. See [cost near a repeller](paths.md#cost-near-a-repeller) | `path_repeller_sample_segment`, `path_segment_cost_modifier` in [path.cpp](../../src/ai/movement/path.cpp) |
| Friends who follow a leader can choose places far away from the leader | A place loses points between the near and the far distance. At or beyond the far one it gets the full points of a near one again | `firing_position_score_squad_spacing` in [firing_position_scoring.cpp](../../src/ai/fighting_places/firing_position_scoring.cpp) |
| A formation on a scripted route gathers in the wrong place | The starting point of the route is looked up and never used as the gathering place. What stands there instead is the difference between the two ends of the route | `actor_behavior_formation_move` in [actor_behavior_formation.cpp](../../src/ai/behaviors/actor_behavior_formation.cpp) |
| In four of the six formations the followers go to places that nobody worked out | The function says that it found a place and leaves the coordinates as they were | `actor_formation_place_member` in [actor_behavior_formation.cpp](../../src/ai/behaviors/actor_behavior_formation.cpp) |
| A character whose target has just gone can move as if it were in some other place | Keeping a distance, firing from a wedge and regrouping in cover do not ask whether there still is a target. Inspecting a place and stalking do not ask whether anything is known of it. They then read memory that is not theirs. Mended in the port | [actor_behavior.cpp](../../src/ai/behaviors/actor_behavior.cpp), [actor_behavior_formation.cpp](../../src/ai/behaviors/actor_behavior_formation.cpp), [actor_behavior_cover_regroup.cpp](../../src/ai/behaviors/actor_behavior_cover_regroup.cpp), [actor_behavior_inspect.cpp](../../src/ai/behaviors/actor_behavior_inspect.cpp), [actor_behavior_stalk.cpp](../../src/ai/behaviors/actor_behavior_stalk.cpp) |
| A searching character that stands still can keep its aim on one place too long | The aim should end after three seconds or a third of the search, whichever is longer. The counter of the remaining time is set and never counts down | `actor_behavior_track_target_start` in [actor_behavior_track_target.cpp](../../src/ai/behaviors/actor_behavior_track_target.cpp) |
| A character, not yet alarmed, that finds a dead friend suspects the last enemy on its list, not the nearest | The search never lowers its limit after a find. A player on the list comes first | `actor_on_finding_ally_body` in [actor_props.cpp](../../src/ai/actor_props.cpp) |
| A character that stands on a lift or another object can run from a grenade in the wrong direction | The chosen direction is turned from the level's into the object's own directions twice | `actor_behavior_flee_projectile_start` in [actor_behavior_flee_projectile.cpp](../../src/ai/behaviors/actor_behavior_flee_projectile.cpp) |
| A flyer that finds no way to a post can choose the same post again and again | A post leaves the list after several failures. For a flyer the count starts anew at every failure and never passes one | `path_build_flight_route` in [actor_flight_paths.cpp](../../src/ai/movement/actor_flight_paths.cpp) |
| A character with three weapons can overlook the third, or reach for a third that is not there | The code for the third place looks into the second | `actor_behavior_choose_weapon_trigger` in [actor_behavior_taunt.cpp](../../src/ai/behaviors/actor_behavior_taunt.cpp) |
| After a scripted "deploy the weapon", the next order of the same script to enter a vehicle, form up, run a behavior or deploy again ends at once | The mark "already started" stays set from the first order | `command_script_stop_order` in [command_scripts.cpp](../../src/ai/squads/command_scripts.cpp) |
| A character told to walk to a point can run past it | The orders "walk there and turn" and "set off" have no speed of their own and take the one that an earlier order left. A speed also means "do not stop there" | `command_script_set_move_goal` in [command_scripts.cpp](../../src/ai/squads/command_scripts.cpp), `command_script_set_move_and_face` in [hs_game_evaluators.cpp](../../src/scripts/hs_game_evaluators.cpp) |

## Multiplayer

| What goes wrong | When, and why | Where |
| --- | --- | --- |
| A planted bomb can go off sooner than the rules say | After subtracting the first second, the game caps the remaining fuse at the return time of a dropped bomb or 5 seconds, whichever is longer | `ctf_objective_update` in [ctf_assault.cpp](../../src/game_rules/ctf_assault.cpp) |
| With nonnegative weights only the first variation of a line can play, and a rare one plays often | The game compares the random number the wrong way round. A first variation meant for one time in ten is chosen nine times in ten, the later ones never. Otherwise the game requests the ordinary line if there is one | `game_engine_event_play_sound` in [game_engine_event_responses.cpp](../../src/game_rules/game_engine_event_responses.cpp) |
| A player who arrives on a teleporter that leads on can keep others from using it | Only the nearest player on foot is looked at, even if that one may not go yet | `teleporter_update` in [teleporters.cpp](../../src/game_rules/teleporters.cpp) |
| In the first six seconds of a game, earlier attackers get no credit when an enemy falls to death or dies by their own grenade | The game reads the negative cutoff tick as unsigned. No hit is later. After that, the [largest eligible total](damage_and_shields.md#who-gets-the-kill) wins. The cutoff tests only the time of the last hit in each record | `game_engine_score_unit_death` in [multiplayer_score_tracking.cpp](../../src/game_rules/multiplayer_score_tracking.cpp) |
| The marker over a planted bomb stays full for the first half of the fuse | The rules set no fuse, and the return time does not cut it short. The bomb then burns for 10 seconds and the marker counts on 5 | `ctf_marker_add_item_icon` in [ctf_assault.cpp](../../src/game_rules/ctf_assault.cpp) |
| Glass and other breakable surfaces can fall out of step across machines, normally after the 225th in one part of a map | A surface without a number holds 255. The test for "none" looks for -1, so 255 is taken for a surface of the last group | `breakable_surface_build_groups` in [breakable_surface_groups.cpp](../../src/network/simulation/breakable_surface_groups.cpp) |
| The game can count a second of ball possession twice | When the carrier earns a point, the scoring function and then the timer each ask to add a second. The points are right, and the tables after a game do not show this time. It stands in the results for the online service | `oddball_update_ball`, `oddball_award_carrier_point` in [team_ball_scoring.cpp](../../src/game_rules/team_ball_scoring.cpp) |

## Sound

| What goes wrong | When, and why | Where |
| --- | --- | --- |
| A shot that passes close sounds closer than it is, and one that passes farther sounds much too far away | The direction to the shot keeps its length and is multiplied by the distance, which gives the distance squared. At a distance of one unit it is right | `sound_play_projectile_flyby` in [sound_play_requests.cpp](../../src/sound/sound_play_requests.cpp) |
| The sound of an overheating weapon can fade out too early | Some animations fade the sound of the one before. This sound should be spared by its animation's name, but the name is kept in half its size and never compares as equal | `first_person_weapon_set_animation` in [first_person_users.cpp](../../src/cameras/first_person_users.cpp) |
| A sound that should be heard along the whole height of a shaft starts only near the foot of it | Between the base and top of the column, loudness counts only the distance to the side. Whether it may start is decided by the straight distance to its foot | `object_looping_sound_update` in [object_looping_sound_playback.cpp](../../src/sound/object_looping_sound_playback.cpp), `sound_has_listener_in_range` in [sound_spatialization.cpp](../../src/sound/sound_spatialization.cpp) |
| The sounds for entering and leaving a place with its own acoustics never play | The list of places to compare with is cleared and never filled | `sound_listener_update_environments` in [sound_looping_paths.cpp](../../src/sound/sound_looping_paths.cpp) |
| A sound with 32 variations can repeat early | On the console `(1 << 32) - 1` gives 0. The game treats all variations as used and resets the mask on every draw. On the first reset it remembers only the previous choice, if there was one | `sound_choose_unused_permutation` in [sound_permutation_selection.cpp](../../src/sound/sound_permutation_selection.cpp) |
| A looping track gets no random pitch variation at startup | The random part of the pitch is drawn between the lower limit and the lower limit | `looping_sound_track_start_sound` in [looping_sounds.cpp](../../src/sound/looping_sounds.cpp) |
| A script that plays a sound with two volumes changes nothing with them | The function takes both and uses neither | `sound_impulse_slot_play_permutation` in [sound_impulse_playback.cpp](../../src/sound/sound_impulse_playback.cpp) |

## Picture

| What goes wrong | When, and why | Where |
| --- | --- | --- |
| In the second window of a split screen an object can lose its light and appear flat | The game reuses lighting from the first window even when the second draws the object at a different level of detail. The port's [`HALO2_PORT_SPLIT_SCREEN_DETAIL`](../../port/docs/settings.md) setting, off by default, makes the game calculate the lighting again | `light_transfer_light_object` in [fullscreen_passes.cpp](../../src/rendering/fullscreen_passes.cpp) |
| Walls and models of the next room can come late | The game asks for the rooms next to those in view. After the first find it goes on in the found room's list of doors and can miss other doors of the first room | `cluster_predict_adjacent_resources` in [render_visibility_lists.cpp](../../src/rendering/render_visibility_lists.cpp) |
| Some particles fall through vehicles and bodies | Particles set to hit only these ask for no test at all. The test looks only for structure, fog planes, scenery or an explicit request to test for collisions | `particle_resolve_collisions` in [particle_motion_rules.cpp](../../src/effects/particle_motion_rules.cpp) |
| Some particles slide along a surface where they should bounce | Bounce and friction that differ from particle to particle are never worked out and stay at zero | `particle_resolve_collisions` in [particle_motion_rules.cpp](../../src/effects/particle_motion_rules.cpp) |
| Electric arcs on objects can run faster in split screen or when several are in view | Arcs without a record of their own share one clock, which advances a thirtieth of a second per arc drawn | `liquid_draw` in [liquid_draw.cpp](../../src/effects/liquid_draw.cpp) |
| A light marked to keep its shadow can lose it in the distance if it is not spherical | The light reaches several parts of a level. The line that should turn the shadow on again asks whether the address of a mark is missing, not whether the mark is off. The address is always there | `light_mark_shadow_casters` in [render_light_setup.cpp](../../src/rendering/render_light_setup.cpp) |
| An effect meant only for under water, or only for above it, can show on the wrong side when it sits on an object | The game counts the place of the effect from the object, then tests it for water as if it were counted from the level | `effect_emit_particle_system` in [effect_instances.cpp](../../src/effects/effect_instances.cpp) |
| The wind in flags and cloth swells and dies down faster the more cloths there are | Each cloth moves the shared strength on by one step | `cloth_get_wind` in [flexible_surface.cpp](../../src/effects/flexible_surface.cpp) |
| A cloth that hangs on five or six markers has several pins that follow the first one | The list of markers starts with 0, 1, 2, 3. The last two are left at zero | `cloth_choose_attachments` in [flexible_surface.cpp](../../src/effects/flexible_surface.cpp) |
| When a part of an object changes its shape, only the first effect on the object finds its new place | The loop ends after the first one, even if that has long gone | `object_update_effect_locations` in [effect_instances.cpp](../../src/effects/effect_instances.cpp) |
| The sheet of water can end short of the picture's sides | Its width leaves out the margin that a television hid. Mended in the port | `water_update_transform` in [render_queue.cpp](../../src/rendering/render_queue.cpp) |

## Animation

| What goes wrong | When, and why | Where |
| --- | --- | --- |
| Somebody who walks slowly can take all steps of a stride at once each time the stride starts over | The slow stride takes its place from the fast one. When that jumps back to its start, the slow one runs back too and reports every step on the way | `s_animation_state::update` in [animation_state.cpp](../../src/animation/animation_state.cpp) |
| A footstep can come twice or not at all when somebody changes between slow and fast | The two strides move on one after the other, and the right to report changes hands in between | `s_animation_state::update` in [animation_state.cpp](../../src/animation/animation_state.cpp) |
| A step or an effect at the very end of an animation can come twice | The last tick reports what lies between the old place and the new one, then once more from the old place to the end | `c_animation_channel_advance` in [animation_playback_sampling.cpp](../../src/animation/animation_playback_sampling.cpp) |
| Parts of a body can sit in the wrong place in some animations | The animation holds one joint at a fixed place of the body, and what hangs on this joint is moved along. All three parts of that move go into the first coordinate | `component_apply` in [animation_node_sampling.cpp](../../src/animation/animation_node_sampling.cpp) |
| A character can misjudge how far its blow carries | The way that the body moves during the blow is added up with one number for each frame, where a frame has two to four. Forward, sideways and turning get mixed | `animation_measure_travel_distances` in [animation_graph_lookups.cpp](../../src/animation/animation_graph_lookups.cpp) |

## Menus and display

| What goes wrong | When, and why | Where |
| --- | --- | --- |
| With messages enabled, a timed message from a level leaves a blank space for about a quarter of the allotted time | Only the prompt for a button supplies words there. The time is short because all players share one countdown, and each of the four places for a player takes a tick off it, empty ones too | `hud_messages_update`, `hud_draw_player_messages` in [hud_message_display.cpp](../../src/menus_and_screens/hud/hud_message_display.cpp) |
| The bar on the screen for joining a game stays empty | The function that gives the words for each stage always gives zero for the progress | `session_join_get_progress` in [session_lobby.cpp](../../src/menus_and_screens/session_lobby.cpp) |
| Text on the display can come late | The game first waits for the letters of the font used last, not of the text's own. When it draws, it asks for the right ones, and the whole text waits for them | `new_hud_text_is_ready` in [new_hud_widget_layout.cpp](../../src/menus_and_screens/hud/new_hud_widget_layout.cpp) |
| The picture of the stowed weapon can look denser than the others | It is drawn twice, so its see-through parts can lie over each other | `new_hud_status_draw` in [new_hud_state_and_layouts.cpp](../../src/menus_and_screens/hud/new_hud_state_and_layouts.cpp) |
| On a 60 Hz television the menus run 1 percent slow at 30 pictures a second and 4 percent at 60 | Their clock adds each picture's time in whole milliseconds and drops the rest | `window_manager_update` in [window_manager.cpp](../../src/menus_and_screens/window_manager.cpp) |

## Levels and scripts

| What goes wrong | When, and why | Where |
| --- | --- | --- |
| The value a loud shot switches off never recovers with time | An object can follow a value that falls with a loud shot and should return between 15 and 20 seconds after it. A test for "more than one second" comes first and gives zero | `loud_shot_get_function_value` in [object_base_type.cpp](../../src/objects/object_base_type.cpp) |
| A door or lift that a script moves starts and stops smoothly one way and with a jerk the other | On the way back the speed is negative. The game puts the end of acceleration before the starting point and the start of braking past the destination | `device_motion_start` in [devices.cpp](../../src/objects/devices.cpp) |
| A script that waits for the player to press Use on a gamepad never notices it | The game notes for the script what is pressed, and works out the press of Use only later | `player_control_update_action_flags` in [player_control_view.cpp](../../src/players/player_control_view.cpp) |
| Waking a sleeping script can cut off a part of it that never waited | The game looks for the command "sleep until" by its number, 21, and takes a call of the level's own script number 21 for it | `hs_thread_wake` in [hs_evaluation.cpp](../../src/scripts/hs_evaluation.cpp) |
| A script can sleep through the first call that should wake it | Another script had sent it to sleep for a time. When that time is over, its mark stays, and the next call only puts back what the script had been waiting for before | `hs_thread_wake` in [hs_evaluation.cpp](../../src/scripts/hs_evaluation.cpp) |
| Objects cross between two parts of a level where they should not, or everywhere | A level lists volumes for several pairs of parts. The search for the end of one pair's list uses the wrong comparison, so the game can include volumes from later pairs or miss all the volumes | `bsp_transition_upper_bound`, `object_can_use_bsp_transition` in [scenario_object_placement.cpp](../../src/maps/scenario_object_placement.cpp) |
| A unit disappears after its second recording although only the first asked for that | The second starts on the same unit before the first is cleared away and takes over its closing orders. A vehicle can stay frozen in the same way | `recorded_animation_start` in [scenario_unit_playback.cpp](../../src/characters/scenario_unit_playback.cpp) |
| A countdown on the display can jump when a script stops it twice | With time left, each stop subtracts the elapsed time even if paused. Each restart adds it to a positive count even if already running | `hud_timer_set_paused` in [hud_message_display.cpp](../../src/menus_and_screens/hud/hud_message_display.cpp) |
| A script that selects a gradual change to toggle always hears "no" | The function remembers the name if it finds it but returns false in every case | `interpolator_select_for_toggle` in [scenario_value_interpolation.cpp](../../src/scripts/scenario_value_interpolation.cpp) |
| A script that counts the objects in a list can get too high a number | The count goes up even when there is no room for the object | `object_list_prepend` in [object_list_creation.cpp](../../src/scripts/object_list_creation.cpp) |
| A stored copy of a level can stay in use after a file it needs has changed | Only the shared campaign file reaches the code that checks the times of its dependencies. The next test excludes that very file, so the comparison never runs | `cache_files_open_slots` in [cache_file_reads.cpp](../../src/maps/cache_file_reads.cpp) |
| A clock shows one o'clock in the first hour after midnight | Hour 0 is raised to 1 before the game takes the hour on a face of twelve | `clock_hour_get_function_value` in [object_base_type.cpp](../../src/objects/object_base_type.cpp) |

## Saving

The port [defers deletion during a rename](../../port/runtime/docs/saves.md#how-the-port-protects-a-save)
and [requires a full checkpoint read](saving_and_checkpoints.md#what-a-death-does).
The profile can still mark a failed save as complete. [Check the campaign file](../../port/runtime/docs/saves.md#checking-a-copy).

| What goes wrong | When, and why | Where |
| --- | --- | --- |
| Renaming a profile can lose it, or the campaign saved with it | The old save is deleted before the new one is written, so a failure in between leaves neither. And a campaign file that cannot be opened, for whatever reason, counts as missing and is not copied | `file_copy_open`, `saved_game_file_copy_finish` in [saved_game_file_tasks.cpp](../../src/saves/saved_game_file_tasks.cpp) |
| A failed rename can delete another save | The new name is taken after all. Clearing up then deletes whatever has that name, and no message comes. The menus look for a free name first, but take any save that they cannot open for a free one | `saved_game_file_copy_update`, `saved_game_file_write_work` in [saved_game_file_tasks.cpp](../../src/saves/saved_game_file_tasks.cpp) |
| The game can announce a checkpoint or a saved profile that it could not save | The message comes without a look at how the writing ended. After a checkpoint that failed, the next death starts the level anew | `main_perform_checkpoint_save`, `main_perform_profile_save` in [main_requests.cpp](../../src/main/main_requests.cpp) |
| After a death the game can go on with half a checkpoint, or stand still for good | The game does not ask whether the reading worked. It compares only the start of what it has: if that fits, it goes on, and if not, it reads again without end | `game_state_restore_selected_save` in [game_state_memory.cpp](../../src/saves/game_state_memory.cpp) |
| A profile counts as having a saved campaign although the save failed | The game mostly writes in the background. The mark is then set as the writing starts and stays when it fails. Only if the game has to wait for the writing does it look at the end of it | `game_state_save_to_profile` in [game_state_memory.cpp](../../src/saves/game_state_memory.cpp) |

## Physics

| What goes wrong | When, and why | Where |
| --- | --- | --- |
| The same crash between a vehicle and a loose object can come out differently | It depends on which of the two the game looks at first. The search for the exact moment of contact is meant to leave out pairs of vehicles. It looks at the first object twice and never at the second | `c_physlib_component_listener::test` in [physlib_collision_listeners.cpp](../../src/physics/physlib_collision_listeners.cpp) |
| Somebody who moves fast over a piece of scenery can be slowed down as if by a blow | A body takes a blow when it comes at a surface fast enough, or when it moves fast and catches on an edge. For an edge the direction of the contact differs from that of the surface. When the surface belongs to scenery, the game adds the scenery's place in the level to the direction, which then points anywhere | `physlib_contact_is_face_on` in [physlib_collision_listeners.cpp](../../src/physics/physlib_collision_listeners.cpp), `physlib_contact_try_record_impact` in [physlib_contact_impact.cpp](../../src/physics/physlib_contact_impact.cpp) |
| With very many objects around, the game can act on memory that belongs to something else | A body at rest gave up its record to make room, and the same step still looks for this record to update the object. Mended in the port | `physlib_entity_request_late_update` in [physlib_world.cpp](../../src/physics/physlib_world.cpp) |

## When you build something else from it

These faults can appear if you change the compiler, the frame rate, the weapons or the game types.

**Another compiler.** The code uses values that it never set, or writes where it has no room. What
then happens depends on what the compiler keeps in that place. Each is mended in the port, in the
file named.

| What can go wrong | What is not set | Where |
| --- | --- | --- |
| Crates that settle on each other lie differently | the distance of a contact that was not found | `physlib_weld_entry_append` in [physlib_weld_entry_append.cpp](../../src/physics_library/compound_contacts/physlib_weld_entry_append.cpp) |
| A group of characters overlooks an object that lies in no part of the level | the word in front of the table that says which parts are near | `clump_update_prop_list` in [ai_clumps.cpp](../../src/ai/ai_clumps.cpp) |
| A model in a menu takes on the fog of the picture before it | whether there is fog, and whether the view is scaled | `render_scene_in_rectangle` in [render_single_views.cpp](../../src/rendering/render_single_views.cpp) |
| A carried flag, ball or bomb is missing from a shadow that a script asked for | the kind of the group that the carrier is drawn in | `visibility_submit_object` in [visible_object_submit.cpp](../../src/rendering/visible_object_submit.cpp) |
| A weapon that a character sets up on its stand gets an order to pause its animation | whether to pause | `unit_action_place_deployed_weapon` in [unit_actions.cpp](../../src/characters/unit_actions.cpp) |
| Equal sounds do not share a voice | the unused bytes of a sound's place, which are compared too | `sound_marker_initialize` in [sound_play_requests.cpp](../../src/sound/sound_play_requests.cpp) |
| A neighboring variable changes when a unit begins to wander | nothing: three numbers go into room for two | `unit_begin_wandering` in [unit_object_type.cpp](../../src/characters/unit_object_type.cpp) |

**Another number of pictures.** Cloth takes one step a picture and ignores the time it is given
(`cloths_update` in [flexible_surface.cpp](../../src/effects/flexible_surface.cpp)).
[What moves by the picture](../../port/compat/docs/picture_and_clock.md) lists everything that would
run too fast.

**A weapon with four steps of zoom.** In a network game the fourth step arrives as "no zoom". Its
number needs three bits and gets two (`player_action_encode` in
[simulation_update_encoding.cpp](../../src/network/simulation/simulation_update_encoding.cpp),
`simulation_write_player_control` in
[simulation_player_control_encoding.cpp](../../src/network/simulation/simulation_player_control_encoding.cpp)).

**Game types of your own.** The checks of the rules refuse a type they do not know. Once they let
yours through, an online or system link game of it gets the mode in which every machine runs the
whole game in step (`game_variant_get_simulation_kind` in
[session_states.cpp](../../src/network/session_states.cpp)). A guest then stands still. The
host's message leaves out the mark that a tick should run (`simulation_update_encode` in
[simulation_update_encoding.cpp](../../src/network/simulation/simulation_update_encoding.cpp)), and without it
`game_loop_tick` in [game_loop.cpp](../../src/main/game_loop.cpp) moves neither the world nor the clock.

## Looks odd, may be meant

| What | Why it is not above | Where |
| --- | --- | --- |
| The physics turns nobody along with a turning platform | the turn is worked out and replaced by none a few lines later. Another function turns a player's view along with the platform | `physlib_component_sample_point_motion` in [physlib_contact_properties.cpp](../../src/physics/physlib_contact_properties.cpp) |
| Somebody who gets in or out pushes the vehicle down only if the vehicle is attached to another object | nothing says why the other vehicles are left out | `biped_apply_vehicle_seat_impulse` in [vehicle_seat_impulse.cpp](../../src/vehicles/vehicle_seat_impulse.cpp) |
| A blow with a melee weapon finds no target in the last part of its longer reach | the allowed angle falls to zero at about 1.7 of 2 units, which may be the limit that was wanted. A fast lunge finds its target in another way | `biped_melee_target_is_reachable` in [bipeds.cpp](../../src/characters/bipeds.cpp) |
| A character pushed off its post compares a squared distance with a plain one | nothing says which distance was wanted | `actor_behavior_hold_position_move` in [actor_behavior_hold_position.cpp](../../src/ai/behaviors/actor_behavior_hold_position.cpp) |
| When adjusting a hit, the game can search the object's own tree with a point of the level | what it does to the place of the hit depends on where the object stands | `collision_trace_line` in [collision_queries.cpp](../../src/physics/collision_queries.cpp) |
| Picking up a second weapon clears the request to use something, not the one to switch | nothing after it reads the request to switch | `player_perform_action_requests` in [player_lifecycle.cpp](../../src/players/player_lifecycle.cpp) |
| After a change of character in the middle of a life the player still sees the old arms | the body stays the old one too until the next life, so the two fit. But the game asks for new arms at every tick, and the function acts only on a new body | `first_person_users_tick_all` in [first_person_users.cpp](../../src/cameras/first_person_users.cpp), `first_person_user_set_unit` in [first_person_user_unit.cpp](../../src/cameras/first_person_user_unit.cpp) |
| An assist can be for a wound that healed long ago | For a player death with a positive assist threshold the game checks all four damage records regardless of age. To make room for a new attacker, it keeps the largest total and replaces the oldest of the other three | `game_engine_score_unit_death` in [multiplayer_score_tracking.cpp](../../src/game_rules/multiplayer_score_tracking.cpp), `unit_remember_attacker` in [unit_object_type.cpp](../../src/characters/unit_object_type.cpp) |
| The plan of a grenade throw counts the enemies near the point and does nothing with the number | nothing says what it was wanted for | `actor_plan_grenade_throw` in [actor_grenade_preparation.cpp](../../src/ai/actor_grenade_preparation.cpp) |
| New scenery forgets that its idle animation plays | no code reads the mark | `scenery_create` in [scenery.cpp](../../src/objects/scenery.cpp) |
| The game cannot notice that reading a gamepad failed | it takes the answer for an error only if it is negative, and the read gives zero or a positive number. A pad leaves the list when the game looks for changes, just before it reads. If it is pulled out between the two, its last state counts once more. The port skips the failed read | `input_read_gamepads` in [input_gamepads.cpp](../../src/players/input_gamepads.cpp) |
| Shadow maps have one sample for each pixel, although by default the game requests four before it draws them | that setting counts for the back buffer only, and a shadow map is already the target by then | `shadow_map_states_begin` in [render_pass_states.cpp](../../src/rendering/render_pass_states.cpp) |
