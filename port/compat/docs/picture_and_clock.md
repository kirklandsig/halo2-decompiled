# What moves by the update, by the drawn picture, by the clock

The game draws 30 pictures a second and moves its world 30 times a second. This page is for a fork that wants to draw
more: which part of the game would then go too fast, and which not. The port itself [stays at the console's
rate](../../README.md#how-to-help). The tables name the game's functions, with the file of `src/` that has them.

## How the game keeps time

- **The main loop** (`main_loop_run_frame`, main_loop_frame.cpp) makes one picture a turn. `main_time_advance_frame`
  (main_frame_timing.cpp) gives the time since the last one, counted in the display's refreshes over the display's rate
  (`g_video_refresh_rate`, 60 or 50). In a game it waits for at least two refreshes, which is what holds the game to
  **30 pictures a second**; `main_time_wait_for_vblank` does the waiting. The menus' screens behind the main menu wait
  for one, so they are drawn up to 60 times a second as they are.
- **Updates**: `game_time_compute_frame_ticks` (game_time.cpp) turns that time into 30 updates a second. It
  keeps what is left over for the next picture, so a picture has none, one or two; more than two are dropped and the
  game runs slower than the clock. `game_loop_tick` (game_loop.cpp) is one update.
- **With 60 pictures a second**, that is when `main_time_advance_frame` waits for one refresh and not for two, every
  second picture has no update. Nothing in `game_time_compute_frame_ticks` has to change.

Three kinds of thing follow. What takes the picture's time is right at any rate. What belongs to the update keeps its
speed and moves in 30 steps a second, however many pictures are drawn. **What takes one step a picture and asks for no
time goes twice as fast with 60.**

In the tables, *counted* means that [the test at the end of this page](#counting-it-in-the-running-game) has counted the
function's calls in the running game. *Read* means that nothing it played had the thing, and the row is from the source
alone.

## Twice as fast with 60 pictures: these need the time

| Function | File | What steps once a picture | With 60 pictures | Known by |
|---|---|---|---|---|
| `player_control_apply_look_delta` | player_control_view.cpp | the player's view levels itself while walking, by a share of the *update's* length; the up and down limits of a seat move by 0.0123 (0.7 degrees) | levels twice as fast; limits close twice as fast | counted |
| `player_control_build_action` | player_control_action_builder.cpp | counts pictures: how long the zoom button is held (over 15 goes back to the old zoom when let go), and how long the stick is forward before the view levels itself | half as long to hold, half as long to wait | counted |
| `simulation_controller_set_action` | simulation_event_queue.cpp | keeps a player's action for the update; the next picture's replaces it | a button let go before the next update is **lost**, and so is the one action that `player_control_read_gamepad` gives for a single picture (the first picture of the accept button), whenever that picture has no update. Actions must add up until an update has taken them | counted |
| `simulation_world_submit_local_actions` | simulation_world_and_updates.cpp | hands the players' actions on; a guest in a system link or online game sends them | sent twice as often | counted, a guest's part read |
| `fade_list_rank_and_fade`, from `light_gather_visible` and `shadow_gather_casters` | render_lights_shadows_sky.cpp | the lights (3) and shadows (4) that a window draws fade in and out in 14 and 20 pictures (steps of 0.01 and 0.005 that add up) | twice as fast | counted |
| `object_render_state_update_lighting`, `packed_color_approach`, `vector3d_approach_direction_and_length` | object_lighting_update.cpp, render_lights_shadows_sky.cpp | the light on an object: asked for again after 3 to 60 pictures, then blended by a share a picture | light follows twice as fast, and twice the work | counted |
| `cloths_update`, `cloth_move_vertices`, `cloth_get_wind` | flexible_surface.cpp | **cloth**: the time it is given is not used; one step a picture, its wind too | twice as fast | `cloths_update` counted, the rest read |
| `antenna_simulate`, from `antennas_chains_advance_all` | flexible_chain.cpp | chains and antennas take the time, but their stiffness is a share a picture | stiffer | read |
| `level_wind_update`, `level_wind_sample_noise` | level_wind.cpp | the wind of a map's areas: a random step a picture, and gusts placed by a count of pictures | gusts twice as fast (smoke, sparks, chains) | `level_wind_update` counted |
| `weather_particles_update` | view_projection_and_weather.cpp | rain and snow: fall by the time, but the sideways drift takes a random step a picture | drifts more restlessly | read |
| `layered_fog_update_wind` | view_projection_and_weather.cpp | drifting fog: moves by the time, turns by a share a picture | turns twice as fast | counted in the menus |
| `exposure_update`, `exposure_histogram_measure_range` | fullscreen_passes.cpp | the picture's brightness, looked at every 8 pictures and a fifth of each look counts | the eye gets used to light twice as fast | `exposure_update` counted |
| `screen_transition_smooth_progress` | render_lights_shadows_sky.cpp | the menus' change of screen, smoothed by 0.92 a picture | smooths half as long | read |
| `liquid_draw` | liquid_draw.cpp | electric arcs that belong to no object: 1/30 of a second at each drawing | run twice as fast (four times with two windows) | read |
| `hud_draw_player_messages` | hud_message_display.cpp | while the score list is open, messages are kept by adding one update a picture to their time | they get younger, and stay longer afterwards | counted |
| `window_manager_update` | window_manager.cpp | the menus' clock adds the picture's time in *whole* milliseconds | loses 0.67 of each 16.67: 4 percent slow. The screens behind the main menu lose that already when they are drawn at 60. At 30 pictures the loss is 1 percent | counted |

## No harm: counts of pictures that only wait or remember

| Function | File | What it counts |
|---|---|---|
| `visibility_slots_begin_frame`, `visibility_slots_read_results`, `visibility_slots_draw`, `water_test_visibility` | render_filters_and_visibility.cpp | how much of a glare or a light is seen, answered two pictures later: fresher with 60 |
| `render_draw_game_views` | render_frame_views.cpp | up to three pictures held back after a jump of the camera, while shapes and textures come in |
| `object_cached_state_acquire`, `geometry_cache_update`, `texture_cache_advance_frame`, `font_cache_update` | object_lighting_cache.cpp, geometry_cache_blocks.cpp, xbox_texture_cache_update.cpp, font_character_loading.cpp | the age of what the caches hold (lights, shapes, textures, letters) |
| `texture_cache_update_scale` | texture_cache_bitmaps.cpp | textures' sharpness when their cache is full, by steps of 0.01 to 0.05: reacts sooner |
| `particle_emitter_update_particles` | particle_simulation.cpp | whether particles were drawn in the last picture |
| `antennas_chains_advance_all` | flexible_chain.cpp | a chain rests when it was not drawn for 5 pictures |

## Right at any rate: these take the picture's time

| What | Function and file |
|---|---|
| **Player's look**: stick, turning speed, aim | `player_control_submit_local_actions` (player_control_action_submission.cpp), `player_control_build_action`, `player_control_read_gamepad` |
| **Camera** | `camera_modes_update` (camera_modes.cpp) and the camera it calls; `camera_observer_update_all` (resource_requests.cpp) blends from one to the next |
| **Effects**: particles, trails, screen effects, fog and weather's strength | `game_loop_frame_update` (game_loop.cpp) hands the time to `effects_advance_frame`, `particle_systems_advance_roots`, `contrails_advance_frame`, `camera_tumbling_axes_update`, `weather_fade_update`, `liquids_update` (arcs), `interpolators_update` |
| **Rumble** | `rumble_advance_gamepad_effects` (gamepad_rumble.cpp) |
| **Menus** | `window_manager_update` and everything that reads `g_window_manager_time_ms`; a held direction repeats by milliseconds |
| **Sound** | `sound_system_update` (sound_playback.cpp) once a picture, by the clock of its own (`sound_system_update_time`); `game_looping_sounds_update` with the time |
| **Films** | `bink_playback_poll_frame_and_skip` (movie_player.cpp) asks the film whether its next picture is due |

## Right in speed, but in 30 steps a second: these need a picture between two updates

| What | Function and file |
|---|---|
| Everything in the world: players, vehicles, shots, doors, physics, scripts | `game_loop_tick` (game_loop.cpp) and what it calls |
| **The arms and weapon** in the player's view | `first_person_user_animate_weapons`, `first_person_weapon_compute_nodes`, `first_person_weapon_play_state` (first_person_users.cpp); drawing only takes the last pose (`first_person_arms_attach_to_weapon`, `first_person_model_build`) |
| **The HUD's** numbers, bars, crosshair and fades | `new_hud_update_local_player`, `new_hud_fade_update`, `new_hud_update_warning_sounds`, `new_hud_warning_icons_update` (new_hud_state_and_layouts.cpp); `cutscene_update` (cutscene_state.cpp, titles) |
| The motion sensor | `motion_sensor_sample_players` (radar_blips.cpp) |
| Effects' events (what starts when) | `effect_advance_events` (effect_instances.cpp) |
| What is drawn by the time of the last update: the HUD's blinking, marks on walls, a cutscene's camera and names | `new_hud_widget_get_inputs` (new_hud_state_and_layouts.cpp), `decal_update_lifetime` (decal_records.cpp), `camera_scripting_animation_matrix_get` (cutscene_camera_motion.cpp), `player_name_get_opacity` (game_engine_shared_rules.cpp) |

The camera turns with every picture but takes its place from the player's body, which moves with the update: without
places between two updates, 60 pictures show a smooth turn and a walk in 30 steps.

## Counting it in the running game

The count needs a program with a call at the start of each function, which the first line builds; a gamepad script that
reaches a game, such as `port/play/scripts/campaign.txt`; the folder that has your copy's maps folder in it; and its
executable in `HALO2_PORT_XBE`:

    python3 port/link.py --compiler clang --tag count --port-opt 3 --game-opt 2 --flag=-finstrument-functions
    python3 port/compat/update_rate_test.py --tag count --data FOLDER --script FILE --seconds 600 --list build/count.tsv

It tells the game now and then that the display is two or four times as fast, so that pictures with no update, one and
two all come up, and counts each function's calls in each. `--list` writes every function that was called and its side:
how to look up one that is not in the tables above. It ends with status 1 when a function of the tables is on another
side than they say.
