# Reading the game

The game's source is in `src/` and `include/`, in folders by subject. [The map of the folders](../src/README.md)
names them all, and each folder has a page that explains it and lists its files.
Start with [Reading the source](READING_THE_SOURCE.md) to find a file or a function, follow a name or read a record.
For a particular part of the game, look up a word in [Where do I find ...?](#where-do-i-find-) or choose
[a note by subject](#the-whole-game). Each note links to the files it describes.
[Where the notes come from](notes/SOURCES.md) names their first authors and sources.

## Where do I find ...?

Open the linked source file and search for the function name. Where only a note is listed, follow its links to the source.

| Looking for | Note | In the source |
| --- | --- | --- |
| Active camouflage | | `player_activate_powerup` in [player_interaction.cpp](../src/players/player_interaction.cpp); `unit_camouflage_switch`, `unit_camouflage_update` in [unit_object_type.cpp](../src/characters/unit_object_type.cpp) |
| Aim assist, shots that bend to the target | | `player_find_aim_target`, `player_adjust_shot_direction` in [aim_assist.cpp](../src/players/aim_assist.cpp) |
| AI: what an enemy does next | [How a character decides](notes/behaviors.md) | `actor_behavior_run_decision_step` in [actor_behavior_choice.cpp](../src/ai/behaviors/actor_behavior_choice.cpp) |
| AI: what it sees and hears | [What an actor remembers](notes/actor_memory.md) | `prop_rate_visibility`, `prop_rate_audibility` in [actor_props.cpp](../src/ai/actor_props.cpp) |
| AI: where enemies come from | | `squad_spawn` in [squad_management.cpp](../src/ai/squads/squad_management.cpp) |
| Announcer, medals | | `game_engine_player_death` in [game_engine_shared_rules.cpp](../src/game_rules/game_engine_shared_rules.cpp); `game_engine_event_play_sound` in [game_engine_event_responses.cpp](../src/game_rules/game_engine_event_responses.cpp) |
| Ball, hill, territories, juggernaut | | `oddball_update_ball` in [team_ball_scoring.cpp](../src/game_rules/team_ball_scoring.cpp); `hill_update_scores`, `territories_update_scores` in [hill_and_territories.cpp](../src/game_rules/hill_and_territories.cpp); `juggernaut_set` in [juggernaut.cpp](../src/game_rules/juggernaut.cpp) |
| Betrayal, removing the betrayer | | `player_betrayal_record_kill`, `player_can_boot_betrayer` in [player_betrayal_limits.cpp](../src/game_rules/player_betrayal_limits.cpp) |
| Camera | | `camera_modes_update` in [camera_modes.cpp](../src/cameras/camera_modes.cpp) |
| Charged shot | | `weapon_trigger_begin_charging`, `weapon_trigger_fire_charged_shot` in [weapons.cpp](../src/weapons/weapons.cpp) |
| Checkpoint, saving | [Saving and checkpoints](notes/saving_and_checkpoints.md) | `checkpoint_sequence_update` in [checkpoint_sequence.cpp](../src/saves/checkpoint_sequence.cpp) |
| Controller, look speed | | `player_control_read_gamepad` in [player_control_gamepad_input.cpp](../src/players/player_control_gamepad_input.cpp) |
| Cutscene: camera, titles, subtitles | | `camera_scripting_on_director_update` in [cutscene_camera_motion.cpp](../src/scripts/cutscene_camera_motion.cpp); `cutscene_update` in [cutscene_state.cpp](../src/scripts/cutscene_state.cpp). Leaving one early: [What a death does](notes/saving_and_checkpoints.md#what-a-death-does) |
| Death, limp bodies | [The end](notes/damage_and_shields.md#the-end) | `unit_on_death` in [unit_object_type.cpp](../src/characters/unit_object_type.cpp); `biped_activate_ragdoll` in [bipeds.cpp](../src/characters/bipeds.cpp) |
| Difficulty | | `game_lookup_difficulty_modifier` in [game_difficulty_table.cpp](../src/game_rules/game_difficulty_table.cpp). What it changes: search `src/` for `game_get_campaign_modifier` and `game_get_allegiance_modifier` |
| Doors, lifts, switches | [Switches and light fixtures](notes/devices.md) | `device_motion_start` in [devices.cpp](../src/objects/devices.cpp) |
| Driving, turning a vehicle over | [Wheels and hover points](notes/wheels_and_hover_points.md) | `vehicle_on_simulation_tick` in [vehicles.cpp](../src/vehicles/vehicles.cpp); `unit_action_vehicle_flip` in [unit_actions.cpp](../src/characters/unit_actions.cpp) |
| Fall damage | [Damage and shields](notes/damage_and_shields.md) | `biped_check_fatal_descent` in [bipeds.cpp](../src/characters/bipeds.cpp) |
| Flag, bomb | [Flags and bombs](notes/flags_and_bombs.md) | `ctf_objective_update` in [ctf_assault.cpp](../src/game_rules/ctf_assault.cpp) |
| Friendly fire, handicap | | `game_engine_damage_scale_between_players`, `game_engine_get_maximum_shield` in [game_engine_shared_rules.cpp](../src/game_rules/game_engine_shared_rules.cpp) |
| Grenade: a character throws one | [Throwing a grenade](notes/behaviors.md#an-example-throwing-a-grenade) | `actor_behavior_infantry_grenade_trigger` in [actor_behavior_rally.cpp](../src/ai/behaviors/actor_behavior_rally.cpp) |
| Grenade: a player throws one | | `unit_action_create_held_grenade`, `unit_action_release_grenade` in [unit_actions.cpp](../src/characters/unit_actions.cpp) |
| Grenade: it bounces, sticks, explodes | | `projectile_resolve_collision`, `projectile_attach_at_impact`, `projectile_trigger_explosion` in [projectiles.cpp](../src/weapons/projectiles.cpp) |
| Headshot | [Headshots and parts of the body](notes/damage_and_shields.md#headshots-and-parts-of-the-body) | `damage_apply_to_body` in [damage.cpp](../src/weapons/damage.cpp) |
| Health | [Damage and shields](notes/damage_and_shields.md) | `damage_apply_to_body`, `object_advance_timers` in [damage.cpp](../src/weapons/damage.cpp) |
| Hijacking a vehicle | | `player_evaluate_vehicle_interaction` in [player_interaction.cpp](../src/players/player_interaction.cpp); `unit_action_vehicle_board` in [unit_actions.cpp](../src/characters/unit_actions.cpp). A character: `vehicle_board` in [How a character decides](notes/behaviors.md#which-file-holds-what) |
| Host: who it is, who follows if it leaves | [Host election](notes/joining_games.md#host-election) | `network_session_update_host_handoff`, `network_session_handle_election` in [network_session_host_and_peers.cpp](../src/network/network_session_host_and_peers.cpp); `network_session_member_is_better_host` in [network_session_host_choice.cpp](../src/network/network_session_host_choice.cpp) |
| HUD: what the player sees on the display | | `new_hud_render_current_view` in [new_hud_frame.cpp](../src/menus_and_screens/hud/new_hud_frame.cpp); `new_hud_update` in [new_hud_state_and_layouts.cpp](../src/menus_and_screens/hud/new_hud_state_and_layouts.cpp) |
| Jumping | | `biped_update_jump_control` in [bipeds.cpp](../src/characters/bipeds.cpp) |
| Kill: who gets it, assists | [The end](notes/damage_and_shields.md#the-end) | `game_engine_score_unit_death` in [multiplayer_score_tracking.cpp](../src/game_rules/multiplayer_score_tracking.cpp) |
| Level: loading, the next one, its parts | | `main_change_map` in [main_map_transitions.cpp](../src/maps/main_map_transitions.cpp); `level_next_campaign_map` in [level_catalog.cpp](../src/maps/level_catalog.cpp); `structure_change` in [scenario_structure_change.cpp](../src/maps/scenario_structure_change.cpp) |
| Lobby, countdown to the start | | `session_lobby_get_status`, `session_lobby_advance_countdown` in [session_lobby.cpp](../src/menus_and_screens/session_lobby.cpp) |
| Matchmaking | [Finding games](notes/finding_games.md) | `matchmaking_start` in [session_states.cpp](../src/network/session_states.cpp); `matchmaking_update_search` in [matchmaking_search.cpp](../src/network/online/matchmaking_search.cpp) |
| Melee, lunge, a blow from behind | [Shield before body](notes/damage_and_shields.md#shield-before-body) | `unit_strike_melee` in [unit_object_type.cpp](../src/characters/unit_object_type.cpp); `biped_melee_target_is_reachable` in [bipeds.cpp](../src/characters/bipeds.cpp); `biped_lunge_step` in [biped_lunge_and_ragdoll.cpp](../src/characters/biped_lunge_and_ragdoll.cpp) |
| Music | [Looping sound tracks](notes/sound_tracks.md) | |
| Network: what is sent each tick | [Channel bandwidth](notes/bandwidth.md) | `simulation_distribute_tick_update` in [simulation_world_and_updates.cpp](../src/network/simulation/simulation_world_and_updates.cpp) |
| Pause menu | | `c_pause_game_list::handle_item` in [pause_game.cpp](../src/menus_and_screens/pause_game.cpp) for the campaign; `c_mp_pause_game_list::handle_item` in [mp_pause_game.cpp](../src/menus_and_screens/mp_pause_game.cpp) |
| Picking up a weapon, a second one for the other hand | [Player input and unit actions](notes/actions.md) | `player_interaction_pick_up_weapon` in [player_interaction.cpp](../src/players/player_interaction.cpp); `weapon_can_dual_wield` in [weapons.cpp](../src/weapons/weapons.cpp) |
| Profile, game type of your own | [Profiles and game variants](notes/saving_and_checkpoints.md#profiles-and-game-variants) | `player_profile_store` in [player_profile_storage.cpp](../src/saves/player_profile_storage.cpp); `game_variant_validate_or_reset` in [game_variant_validation.cpp](../src/game_rules/game_variant_validation.cpp) |
| Radar (motion sensor) | | `motion_sensor_object_visible`, `motion_sensor_object_moving`, `motion_sensor_render` in [radar_blips.cpp](../src/menus_and_screens/hud/radar_blips.cpp) |
| Rank, level online | | `matchmaking_rating_change_against`, `matchmaking_rating_get_level` in [online_session_and_ratings.cpp](../src/network/online/online_session_and_ratings.cpp) |
| Reloading, overheating | [From trigger to projectile](notes/weapons.md) | `weapon_tick` in [weapons.cpp](../src/weapons/weapons.cpp); `unit_action_weapon_reload` in [unit_actions.cpp](../src/characters/unit_actions.cpp) |
| Respawning: how long | | `game_engine_player_death`, `game_engine_update_player_respawn` in [game_engine_shared_rules.cpp](../src/game_rules/game_engine_shared_rules.cpp) |
| Respawning: where | | `player_choose_spawn_location` in [player_lifecycle.cpp](../src/players/player_lifecycle.cpp); `spawn_point_score` in [player_spawn_influences.cpp](../src/players/player_spawn_influences.cpp) |
| Respawning: beside a partner in the campaign | | `players_update_respawn_countdown` in [player_lifecycle.cpp](../src/players/player_lifecycle.cpp) |
| Respawning: weapons and vehicles | | `game_engine_update_map_items` in [game_engine_shared_rules.cpp](../src/game_rules/game_engine_shared_rules.cpp) |
| Rumble | | `rumble_player_play_effect` in [gamepad_rumble.cpp](../src/players/gamepad_rumble.cpp) |
| Score | [Multiplayer results](notes/multiplayer_results.md) | `game_engine_add_player_score`, `game_engine_add_team_score` in [game_engine_shared_rules.cpp](../src/game_rules/game_engine_shared_rules.cpp) |
| Scripts of a level | | `hs_scheduler_update` in [hs_scheduler.cpp](../src/scripts/hs_scheduler.cpp). Their commands: [hs_game_evaluators.cpp](../src/scripts/hs_game_evaluators.cpp) |
| Shield, overshield | [How a shield fills up again](notes/damage_and_shields.md#how-a-shield-fills-up-again) | `object_advance_timers`, `damage_apply_to_shield`, `object_start_shield_overcharge` in [damage.cpp](../src/weapons/damage.cpp) |
| Skulls (campaign modifiers) | | `campaign_modifier_is_active` in [hud_messages.h](../include/game_rules/hud_messages.h) |
| Spoken lines of characters | | `ai_dialogue_request_actor_line` in [ai_dialogue_requests.cpp](../src/ai/speech/ai_dialogue_requests.cpp) |
| Split screen | | `split_screen_choose_grid` in [view_projection_and_weather.cpp](../src/rendering/view_projection_and_weather.cpp) |
| Sword | | `player_perform_action_requests` in [player_lifecycle.cpp](../src/players/player_lifecycle.cpp); `weapon_drain_battery_on_kill` in [weapons.cpp](../src/weapons/weapons.cpp) |
| Teleporter | | `teleporter_update` in [teleporters.cpp](../src/game_rules/teleporters.cpp) |
| Tick: the order of everything | [The object tick](notes/object_tick.md) | `game_loop_tick` in [game_loop.cpp](../src/main/game_loop.cpp) |
| Voice chat: who hears whom | | `voice_player_settings_choose_route`, `voice_player_settings_update_proximity` in [network_voice.cpp](../src/sound/network_voice.cpp) |
| Weapon that locks on, shot that follows | | `weapon_trigger_begin_lock_on` in [weapons.cpp](../src/weapons/weapons.cpp); `projectile_compute_guidance_point` in [projectiles.cpp](../src/weapons/projectiles.cpp) |
| Zoom | | `unit_can_zoom` in [unit_object_type.cpp](../src/characters/unit_object_type.cpp); `weapon_get_next_zoom_level` in [weapons.cpp](../src/weapons/weapons.cpp) |

For a word that is not here, [search the functions](READING_THE_SOURCE.md#where-to-start).

## Guides

- [Start here](START_HERE.md) covers setup and a first contribution.
- [Recompiling](RECOMPILING.md) explains the whole game build and its remaining gaps.
- [Native port](../port/README.md) covers building and running the game on Windows, Linux, Android and the Mac.
- [Decompiling](DECOMPILING.md) explains the byte comparison and how to check an edit.
- [Matching with lanes](MATCHING_WITH_LANES.md) shows how to divide near misses among agents, score variants and check for lost matches.
- [ByteMatch](DECOMP_DEV.md) explains how the inventory becomes a progress report.
- [Post-mortem](POSTMORTEM.md) describes how the last functions came to match.

[Renames](RENAMES.tsv) maps old names to current ones. [Folders](FOLDERS.tsv) gives each file's old and new paths.
[Progress](PROGRESS.md) and [scores](scores.csv) record the history of matching.
[The tracker](TRACKER.md) follows readability and the port.
The [function inventory](../config/functions.csv) has each function's address, size, owner, source file and match status.
The original [design](history/2026-10-01-project-setup-design.md) and [plan](history/2026-10-01-project-setup-plan.md) describe the first tools.

## The whole game

- [Saving and checkpoints](notes/saving_and_checkpoints.md) · What a checkpoint waits for, and what a death brings back.
- [Faults of the original game](notes/original_faults.md) · What the shipped game does wrong, and which faults the port mends.

## Characters

- [How a character decides what to do](notes/behaviors.md) · How the tree of behaviors is walked, and which file holds which choice.
- [What an actor remembers](notes/actor_memory.md) · How reports from other actors affect a search.
- [Aim and gaze](notes/gaze.md) · Why a unit can look and shoot in different directions.
- [Firing at a moving target](notes/firing.md) · How tracking, lead and a clear line of fire affect a burst.
- [Path search and obstacle markers](notes/paths.md) · How the game compares routes, chooses a vault marker and lines up two animations.
- [Walking and jumping](notes/walking.md) · When a biped slows down, turns or leaves the ground.
- [Footsteps](notes/footsteps.md) · How animation frames, speed and blending select an effect.
- [Player input and unit actions](notes/actions.md) · How one press is consumed and how an action continues.
- [Creature death](notes/creature_death.md) · Why a lethal hit can leave a countdown.
- [Recorded animation playback](notes/recorded_animation.md) · How two formats encode the delay before an event.

## Objects

- [The object tick](notes/object_tick.md) · Why carriers update before riders and some objects wait.
- [Object storage and debris](notes/object_memory.md) · When objects move in memory and how cleanup decides to continue.
- [Object positions and parents](notes/object_positions.md) · How to find a world transform, velocity or nearby object.
- [Damage and shields](notes/damage_and_shields.md) · How a hit goes through the shield to the body, and when a shield fills up again.
- [Crates and equipment](notes/crates_and_pickups.md) · How placement affects motion and where a pickup sound comes from.
- [Switches and light fixtures](notes/devices.md) · What a touch requests and what a fixture copies from the map.
- [From trigger to projectile](notes/weapons.md) · Why spending ammunition and spawning a shot are separate.
- [Flags and bombs](notes/flags_and_bombs.md) · When an objective returns and which players see a warning.
- [Multiplayer results](notes/multiplayer_results.md) · Why player views start four bytes into the entries array.

## Physics

- [Points in air and water](notes/bouncing_points.md) · How drag, buoyancy and bounces share a time step.
- [Antennas](notes/antennas.md) · How a chain follows a marker and catches up after a pause.
- [Cloth](notes/cloth.md) · How pins, links and wind shape a hanging surface.
- [Rigid bodies and joints](notes/joints.md) · How the game chooses a main body and when a joint to the world clears that choice.
- [From bodies to animation nodes](notes/poses_from_bodies.md) · Which parts of a pose physics can replace.
- [Contact impacts](notes/impacts.md) · Why two moving bodies can touch at speed without an impact.
- [Wheels and hover points](notes/wheels_and_hover_points.md) · How ground forces affect grip, engine load and the parking brake.

## Rendering

- [Axes and bounds](notes/axes_and_bounds.md) · How to read a rotation and enumerate the edges of a box.
- [Rotating directional lighting](notes/lighting_rotation.md) · How a rotation acts on each band of spherical harmonics.
- [Light and color at a surface](notes/surface_lighting.md) · Which samples are usable and when the game tries another ray.
- [Attached lights and liquid arcs](notes/lights_and_arcs.md) · How a marker drives a light or a strip of sprites.
- [Depth fading](notes/depth_ramp.md) · How sprites, fog and weather map depth to a fade.
- [Shattering a surface](notes/shattering.md) · How one hit spreads particles across neighboring faces.
- [Decal placement](notes/decals.md) · How the game chooses a projection and clips it across faces.
- [Contrail ribbons](notes/contrails.md) · How shader fields control sampling and which transform ribbons use.

## Sound

- [Sound scenery](notes/placed_sounds.md) · Where the map sets distance, height, cone angles and gain.
- [Looping sound tracks](notes/sound_tracks.md) · How loops start together, crossfade and add occasional sounds.

## Network

- [Finding games](notes/finding_games.md) · How the browser refreshes a host and reuses a full list.
- [Joining a game and choosing a host](notes/joining_games.md) · Who becomes the host, and how message order differs from record order.
- [Channel bandwidth](notes/bandwidth.md) · How the observer decides whether a faster rate helps.
- [Finishing sign-in](notes/sign_in.md) · Which requests run only for a new sign-in.
- [Results servers](notes/results_servers.md) · How the game caches a list and registers one server's key at a time.

## Interface

- [Screen rectangles](notes/screen_quads.md) · How the request selects textures, colors and vertex data.
- [Language and text comparison](notes/language.md) · When the game asks the console and how it compares letters.

## The compiler

- [Calling conventions](DECOMPILING.md#when-the-signature-and-the-call-disagree) explains why an unused argument can survive a link.
- [Operand order and storage](C2_ORDER_RULES.md) explains register ties, expression order and stack slots.
- [Inlining](INLINE_LIMIT.md) shows how the linker decides which calls to expand.
