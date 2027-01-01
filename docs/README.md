# Reading the game

For a first tour, follow [one frame from input to the picture](../src/main/README.md).
[Reading the source](READING_THE_SOURCE.md) explains the names and [the folder map](../src/README.md) shows where to look.
Find a subject below or browse [the notes](#the-whole-game) and [their sources](notes/SOURCES.md).

## Where do I find ...?

Open a linked file and search for the function or field by name.

| Looking for | Note | In the source |
| --- | --- | --- |
| Action prompts | [From object to words](../src/menus_and_screens/hud/README.md#how-it-works) | [`player_find_interaction_target`](../src/players/player_interaction.cpp) finds a nearby object. [`hud_update_action_prompt`](../src/menus_and_screens/hud/hud_prompts_and_item_messages.cpp) picks the message, [`hud_get_message_text`](../src/menus_and_screens/hud/new_hud_state_and_layouts.cpp) finds the words and [`hud_draw_player_messages`](../src/menus_and_screens/hud/hud_message_display.cpp) draws them. |
| Active camouflage | | [`player_activate_powerup`](../src/players/player_interaction.cpp), `unit_camouflage_switch`, `unit_camouflage_update` in [unit_object_type.cpp](../src/characters/unit_object_type.cpp) |
| AI, cover | [Choosing and leaving cover](../src/ai/behaviors/README.md#how-an-enemy-decides-to-take-cover) and [scoring places](../src/ai/fighting_places/README.md#what-makes-a-good-hiding-place) | `actor_find_and_enter_cover` and `actor_behavior_cover_tick` in [actor_behavior_take_cover.cpp](../src/ai/behaviors/actor_behavior_take_cover.cpp) |
| AI, death of a leader | [Reactions](notes/behaviors.md#requests-from-outside) | [`actor_on_ally_death`](../src/ai/actor_props.cpp) can request retreat when a leader dies less than eight units away. |
| AI, how an enemy sees and hears you | [Senses and memory](../src/ai/README.md#how-does-an-enemy-spot-you) | [`prop_ref_update_awareness`](../src/ai/prop_tracking_and_hazards.cpp) checks the line of sight. For range and direction see [`actor_rate_visual_detection`](../src/ai/actor_threat_assessment.cpp). For camouflage and hearing see `prop_rate_visibility` and `prop_rate_audibility` in [actor_props.cpp](../src/ai/actor_props.cpp). |
| AI, what an enemy does next | [From senses to controls](../src/ai/README.md) and [how a character decides](notes/behaviors.md) | [`actor_run_behavior_tick`](../src/ai/actor_lifecycle.cpp) calls [`actor_behavior_run_decision_step`](../src/ai/behaviors/actor_behavior_choice.cpp) to choose a behavior. |
| AI, where enemies come from | [Squads and orders](../src/ai/squads/README.md#how-it-works) | [`squad_spawn`](../src/ai/squads/squad_management.cpp) |
| AI, who fires and who waits | [Firing at a moving target](notes/firing.md) | [`actor_update_weapon_fire`](../src/ai/actor_firing_update.cpp) checks each actor's request. Follow `allow_fire` and `firing_state`. |
| Aim assist, shots that bend to the target | | [`player_adjust_shot_direction`](../src/players/aim_assist.cpp) |
| Aim assist, slowing the turn and tracking a target | | [`player_find_aim_target`](../src/players/aim_assist.cpp) picks the target. [`player_control_read_gamepad`](../src/players/player_control_gamepad_input.cpp) adjusts the turn. |
| Ammunition counter | | [`weapon_get_status`](../src/weapons/weapons.cpp) reads the counts. `new_hud_status_set_weapon` and `new_hud_widget_get_inputs` in [new_hud_state_and_layouts.cpp](../src/menus_and_screens/hud/new_hud_state_and_layouts.cpp) supply the numbers to [`new_hud_draw_text_widget`](../src/menus_and_screens/hud/new_hud_text_drawing.cpp). |
| Announcer, medals | | [`game_engine_player_death`](../src/game_rules/game_engine_shared_rules.cpp), [`game_engine_event_play_sound`](../src/game_rules/game_engine_event_responses.cpp) |
| Automatic doors, how close you have to be | [How a door opens](../src/objects/README.md#how-does-a-door-open) | [`machine_tick`](../src/objects/machine_object_type.cpp) chooses the radius. [`objects_search_by_radius`](../src/objects/object_transforms.cpp) tests for overlap with the unit's bounding sphere. |
| Ball, hill, territories, juggernaut | | [`oddball_update_ball`](../src/game_rules/team_ball_scoring.cpp), `hill_update_scores`, `territories_update_scores` in [hill_and_territories.cpp](../src/game_rules/hill_and_territories.cpp), [`juggernaut_set`](../src/game_rules/juggernaut.cpp) |
| Betrayal, removing the betrayer | | `player_betrayal_record_kill`, `player_can_boot_betrayer` in [player_betrayal_limits.cpp](../src/game_rules/player_betrayal_limits.cpp) |
| Bodies, debris and sparks | [Object cleanup](notes/object_memory.md#dead-bodies-and-cleanup) and [particle limits](../src/effects/README.md#how-it-works) | [`object_garbage_update`](../src/objects/object_base_type.cpp) keeps the list. [`objects_collect_garbage`](../src/objects/object_memory_and_update.cpp) tries the oldest eligible entries first. |
| Camera | [Choosing a view](../src/cameras/README.md#how-it-works) | [`camera_choose_unit_view`](../src/cameras/camera_modes.cpp) selects first person or following for a unit. See `camera_modes_update` for all modes. |
| Camera behind a vehicle | [Following a rider](../src/cameras/README.md#how-it-works) | [`camera_follow_update`](../src/cameras/unit_cameras.cpp) sets the distance and offset. [`camera_shorten_distance_for_walls`](../src/cameras/camera_observer_motion.cpp) pulls the camera closer. |
| Campaign, bringing partners together | [Section changes](../src/maps/README.md#loading-as-you-walk) | [`players_late_update`](../src/players/player_lifecycle.cpp) tests a section trigger. After the switch, [`players_relocate_after_bsp_load`](../src/players/player_creation.cpp) picks a destination and [`player_relocate_on_bsp_switch`](../src/players/player_relocation.cpp) tries to move the partner. |
| Campaign, progress and unlocked levels | [Profiles](notes/saving_and_checkpoints.md#profiles-and-game-variants) and [save folders](../port/docs/saves.md) | [`player_slot_raise_level_reached`](../src/players/player_slot_state.cpp) updates [`furthest_levels`](../include/saves/player_profile_storage.h) by difficulty. The [menu](../src/menus_and_screens/profile_and_variant_screens.cpp) lists levels through the next one. |
| Campaign, saving on quit and losing power during a save | [Going on another day](notes/saving_and_checkpoints.md#going-on-another-day) | [`game_state_save_to_profile`](../src/saves/game_state_memory.cpp) and [`signed_file_write_work`](../src/saves/saved_game_file_tasks.cpp) |
| Charged shot | | `weapon_trigger_begin_charging`, `weapon_trigger_fire_charged_shot` in [weapons.cpp](../src/weapons/weapons.cpp) |
| Checkpoint, when it is safe to save | [What "safe" means](notes/saving_and_checkpoints.md#what-safe-means) | `checkpoint_sequence_update` asks `checkpoint_can_save` in [checkpoint_sequence.cpp](../src/saves/checkpoint_sequence.cpp). |
| Controller unplugged | | [`input_update_device_changes`](../src/players/input_gamepads.cpp) detects removal. [`player_slots_update`](../src/players/player_slots_update.cpp) checks the slots. [`controller_reconnect_dialog_update`](../src/players/player_slot_state.cpp) asks for the controller and pauses only the campaign. |
| Controller, look speed | | [`player_control_read_gamepad`](../src/players/player_control_gamepad_input.cpp) |
| Cutscene, camera, titles and subtitles | [Leaving a cutscene early](notes/saving_and_checkpoints.md#what-a-death-does) | [`camera_scripting_on_director_update`](../src/scripts/cutscene_camera_motion.cpp), `cutscene_title_show`, `cutscene_subtitle_show` and `cutscene_subtitles_are_wanted` in [cutscene_state.cpp](../src/scripts/cutscene_state.cpp) |
| Death, limp bodies | [The end](notes/damage_and_shields.md#the-end) and [cleanup](notes/object_memory.md#dead-bodies-and-cleanup) | [`unit_on_death`](../src/characters/unit_object_type.cpp), [`biped_activate_ragdoll`](../src/characters/bipeds.cpp) |
| Difficulty | [Campaign rules](../src/game_rules/README.md#in-the-campaign) | Search for [`game_lookup_difficulty_modifier`](../src/game_rules/game_difficulty_table.cpp), `game_get_campaign_modifier` and `game_get_allegiance_modifier`. Compare [first firing delay](../src/ai/actor_firing_patterns.cpp), [grenade cooldown](../src/ai/behaviors/actor_behavior_rally.cpp) and [turn rate against player targets](../src/weapons/projectiles.cpp). |
| Doors, lifts and switches | [Switches and light fixtures](notes/devices.md) | [`control_activate`](../src/objects/device_control.cpp) requests a change. [`device_advance_tick`](../src/objects/devices.cpp) moves the device. |
| Driving on the ground | [Wheels and hover points](notes/wheels_and_hover_points.md) | [`vehicle_on_simulation_tick`](../src/vehicles/vehicles.cpp) |
| Driving a flying vehicle | [From stick to motion](../src/vehicles/README.md#how-it-works) | [`unit_update_control_input`](../src/characters/unit_object_type.cpp) takes the driver's controls. [`vehicle_update_flight_physics`](../src/vehicles/vehicles.cpp) computes force and torque. [`vehicle_apply_physics_step`](../src/vehicles/vehicle_physics_step.cpp) changes the velocities. |
| Enemies near a player | [The motion sensor](../src/menus_and_screens/hud/README.md#how-it-works) | `motion_sensor_sample_players` searches for player units every tick and other objects about every half second. `motion_sensor_enemy_nearby` tests only the second list in [radar_blips.cpp](../src/menus_and_screens/hud/radar_blips.cpp). |
| Fall damage from speed in the campaign | [Fatal descent](notes/damage_and_shields.md#from-the-hit-to-the-damage-code) | [`biped_check_fatal_descent`](../src/characters/bipeds.cpp) |
| Falling out of the level | [The grace period](../src/players/README.md#how-it-works) | [`players_late_update`](../src/players/player_lifecycle.cpp) checks [`object_root_is_outside_world`](../src/characters/unit_object_type.cpp). [`object_advance_timers`](../src/weapons/damage.cpp) handles the pending death. |
| Firing a weapon, from trigger to bullet | [How a bullet hits](../src/weapons/README.md#how-does-a-bullet-hit) | [`unit_update_weapon_control`](../src/characters/unit_object_type.cpp), then `weapon_tick` and `weapon_barrel_create_projectiles` in [weapons.cpp](../src/weapons/weapons.cpp) |
| Flag, bomb | [Flags and bombs](notes/flags_and_bombs.md) | `on_objective_dropped` and `ctf_objective_update` in [ctf_assault.cpp](../src/game_rules/ctf_assault.cpp) |
| Flipping an overturned vehicle | [Turning it upright](../src/vehicles/README.md#how-it-works) | [`vehicle_is_overturned`](../src/vehicles/vehicle_overturn_test.cpp) tests the angle. [`player_evaluate_vehicle_interaction`](../src/players/player_interaction.cpp) offers the flip. [`unit_action_vehicle_flip`](../src/characters/unit_actions.cpp) starts it and [`vehicle_update_flip_recovery`](../src/vehicles/vehicles.cpp) continues it. |
| Frame, from input to the picture | [A solo campaign frame](../src/main/README.md) | [`main_loop_run_frame`](../src/main/main_loop_frame.cpp) reads the controls, runs the ticks and calls [`render_draw_and_present_frame`](../src/rendering/render_frame_views.cpp). |
| Friendly fire, handicap | | `game_engine_damage_scale_between_players`, `game_engine_get_maximum_shield` in [game_engine_shared_rules.cpp](../src/game_rules/game_engine_shared_rules.cpp) |
| Grenade, a character throws one | [Throwing a grenade](notes/behaviors.md#an-example-throwing-a-grenade) | [`actor_behavior_infantry_grenade_trigger`](../src/ai/behaviors/actor_behavior_rally.cpp) |
| Grenade, a player throws one | | `unit_action_create_held_grenade`, `unit_action_release_grenade` in [unit_actions.cpp](../src/characters/unit_actions.cpp) |
| Grenade, bouncing, sticking and exploding | | `projectile_resolve_collision`, `projectile_attach_at_impact` and `projectile_trigger_explosion` in [projectiles.cpp](../src/weapons/projectiles.cpp) |
| Grenade, the fuse after it sticks | [Projectile settings](../include/weapons/projectile_datum.h) | [`projectile_attach_at_impact`](../src/weapons/projectiles.cpp) selects `seat_grenade_fuse_time` for boarding or `maximum_fuse_time` with `uses_attachment_timer`. Only a fuse of at least one tick changes the timer rate. The elapsed fraction carries over. |
| Headshot | [Headshots and parts of the body](notes/damage_and_shields.md#headshots-and-parts-of-the-body) | [`damage_apply_to_body`](../src/weapons/damage.cpp) |
| Health | [Damage and shields](notes/damage_and_shields.md) | `damage_apply_to_body`, `object_advance_timers` in [damage.cpp](../src/weapons/damage.cpp) |
| Hijacking a vehicle | | [`player_evaluate_vehicle_interaction`](../src/players/player_interaction.cpp), [`unit_action_vehicle_board`](../src/characters/unit_actions.cpp). For the AI see [`boarding_vehicle`](notes/behaviors.md#which-file-holds-what) |
| Host, who takes over when it leaves | [Host election](notes/joining_games.md#host-election) | `network_session_update_host_handoff`, `network_session_update_election`, `network_session_handle_election` in [network_session_host_and_peers.cpp](../src/network/network_session_host_and_peers.cpp), [`network_session_member_is_better_host`](../src/network/network_session_host_choice.cpp) |
| HUD, widgets and warnings | [Drawing the HUD](../src/menus_and_screens/hud/README.md#how-it-works) | [`new_hud_render_current_view`](../src/menus_and_screens/hud/new_hud_frame.cpp), [`new_hud_update`](../src/menus_and_screens/hud/new_hud_state_and_layouts.cpp) |
| Jumping | [From button to landing](../src/characters/README.md#how-does-a-players-jump-work) | `biped_update_jump_control` checks when to jump. `biped_apply_takeoff_velocity` in [bipeds.cpp](../src/characters/bipeds.cpp) uses the biped's [`jump_velocity`](../include/objects/object_tag_definitions.h) for takeoff speed. |
| Kill, who gets it, assists | [The end](notes/damage_and_shields.md#the-end) | [`game_engine_score_unit_death`](../src/game_rules/multiplayer_score_tracking.cpp) |
| Level, choosing the next one | [Copying a map](../src/maps/README.md#how-it-works) | [`campaign_get_next_map_path`](../src/maps/campaign_map_path.cpp) asks [`level_next_campaign_map`](../src/maps/level_catalog.cpp) for the next map ID. |
| Level, loading and unloading | [How a level gets into memory](../src/maps/README.md#how-it-works) | [`main_change_map`](../src/maps/main_map_transitions.cpp) calls [`main_unload_current_map`](../src/maps/game_map_shutdown.cpp). [`cache_files_load_map`](../src/maps/map_tags_and_load_progress.cpp) reads the new tags. |
| Level, reading ahead and changing sections | [Loading as you walk](../src/maps/README.md#loading-as-you-walk) | [`camera_observer_update_all`](../src/maps/resource_requests.cpp) looks ahead within a section. [`structure_change`](../src/maps/scenario_structure_change.cpp) switches sections. |
| Lobby, countdown to the start | | `session_lobby_get_status`, `session_lobby_advance_countdown` in [session_lobby.cpp](../src/menus_and_screens/session_lobby.cpp) |
| Matchmaking | [The online service](../src/network/online/README.md#how-it-works) | [`matchmaking_start`](../src/network/session_states.cpp), [`matchmaking_update_search`](../src/network/online/matchmaking_search.cpp) |
| Melee, lunge, a blow from behind | [Shield before body](notes/damage_and_shields.md#shield-before-body) | [`unit_strike_melee`](../src/characters/unit_object_type.cpp), [`biped_melee_target_is_reachable`](../src/characters/bipeds.cpp), [`biped_lunge_step`](../src/characters/biped_lunge_and_ragdoll.cpp) |
| Memory, how the game divides it up | [What lasts for a map or a whole game](../src/memory/README.md) | [`physical_memory_reserve_game_range`](../src/memory/physical_memory_stages.cpp) reserves the space. [`game_memory_switch_stage`](../src/maps/main_map_resources.cpp) divides it among systems. |
| Music, starting a loop or switching tracks | [Looping sound tracks](notes/sound_tracks.md) | `hs_looping_sound_start` and `hs_looping_sound_set_alternate` in [hs_game_evaluators.cpp](../src/scripts/hs_game_evaluators.cpp) |
| Network, how fast packets are sent | [Channel bandwidth](notes/bandwidth.md) | [`s_network_observer::build_packet`](../src/network/network_observer_packet_pacing.cpp) |
| Network, player input and the host's tick | [A jump and position corrections](../src/network/simulation/README.md#in-a-distributed-game) | [`simulation_controller_set_action`](../src/network/simulation/simulation_event_queue.cpp) queues client input for the host. [`simulation_distribute_tick_update`](../src/network/simulation/simulation_world_and_updates.cpp) distributes the host's tick. |
| Network, who waits at the start and for how long | [Joining the game](../src/network/simulation/README.md#how-it-works) | `simulation_world_authority_update_joining` and `simulation_world_client_update_joining` in [simulation_world_and_updates.cpp](../src/network/simulation/simulation_world_and_updates.cpp) |
| Objects, creation, motion and removal | [Follow a projectile](../src/objects/README.md#one-projectile-from-creation-to-removal) | [`object_new_from_placement`](../src/objects/object_creation.cpp), [`object_set_position_and_axes`](../src/objects/object_transforms.cpp), [`object_request_deletion`](../src/objects/object_deletion.cpp) |
| Pause menu | | [`c_pause_game_list::handle_item`](../src/menus_and_screens/pause_game.cpp) for the campaign, [`c_mp_pause_game_list::handle_item`](../src/menus_and_screens/mp_pause_game.cpp) |
| Physics, how the game calls the library to move bodies | [One step of the physics world](../src/physics_library/dynamics/README.md#how-it-works) | The game's [`physlib_world_step`](../src/physics/physlib_world_step.cpp) calls [`physlib_world_simulate_step`](../src/physics_library/dynamics/physlib_world_step_sequence.cpp) |
| Picking up a weapon, a second one for the other hand | [Player input and unit actions](notes/actions.md) | [`player_interaction_pick_up_weapon`](../src/players/player_interaction.cpp), [`weapon_can_dual_wield`](../src/weapons/weapons.cpp) |
| Profile, game type of your own | [Profiles and game variants](notes/saving_and_checkpoints.md#profiles-and-game-variants) | [`player_profile_store`](../src/saves/player_profile_storage.cpp), [`game_variant_validate_or_reset`](../src/game_rules/game_variant_validation.cpp) |
| Radar (motion sensor) | [How the lists are updated](../src/menus_and_screens/hud/README.md#how-it-works) | `motion_sensor_sample_players`, `motion_sensor_object_visible`, `motion_sensor_object_moving`, `motion_sensor_render` in [radar_blips.cpp](../src/menus_and_screens/hud/radar_blips.cpp) |
| Rank, level online | | `matchmaking_rating_change_against`, `matchmaking_rating_get_level` in [online_session_and_ratings.cpp](../src/network/online/online_session_and_ratings.cpp) |
| Plasma weapons, overheating | [Heat and recovery](../src/weapons/README.md#where-to-start) | In [weapons.cpp](../src/weapons/weapons.cpp), `weapon_barrel_take_shot` adds heat, `weapon_tick` cools the weapon and `weapon_barrel_can_fire` checks the overheat flag. |
| Reloading | | [`unit_action_weapon_reload`](../src/characters/unit_actions.cpp), then `weapon_magazine_begin_reload` in [weapons.cpp](../src/weapons/weapons.cpp). |
| Respawning after death, beside a campaign partner | [Spawning and regrouping](../src/players/README.md#how-it-works) | [`players_update_respawn_countdown`](../src/players/player_lifecycle.cpp) |
| Respawning, how long | [Before and between points](../src/game_rules/README.md#before-and-between-points) | `game_engine_player_death`, `game_engine_update_player_respawn` in [game_engine_shared_rules.cpp](../src/game_rules/game_engine_shared_rules.cpp) |
| Respawning, weapons and vehicles | | [`game_engine_update_map_items`](../src/game_rules/game_engine_shared_rules.cpp) |
| Respawning, where | | [`player_choose_spawn_location`](../src/players/player_lifecycle.cpp), [`spawn_point_score`](../src/players/player_spawn_influences.cpp) |
| Rumble | | [`rumble_player_play_effect`](../src/players/gamepad_rumble.cpp) |
| Score, `score_limit` and `score_to_win` | [How a match counts its score](../src/game_rules/README.md#how-a-match-counts-its-score) | `game_engine_add_player_score`, `game_engine_add_team_score` in [game_engine_shared_rules.cpp](../src/game_rules/game_engine_shared_rules.cpp) |
| Scripts of a level | [From startup to a call](../src/scripts/README.md#how-it-works) | [`hs_scheduler_map_begin`](../src/scripts/hs_script_execution.cpp) creates threads for startup, dormant and continuous scripts in a loaded scenario, except on distributed clients. [`hs_scheduler_update`](../src/scripts/hs_scheduler.cpp) calls [`hs_thread_run`](../src/scripts/hs_script_execution.cpp) for threads due to run. |
| Script commands | [Following a signature](../src/scripts/README.md#where-to-start) | [`g_hs_functions_table`](../src/scripts/hs_evaluation.cpp) holds 911 built-in slots. |
| Shield, overshield | [How a shield fills up again](notes/damage_and_shields.md#how-a-shield-fills-up-again) | `object_advance_timers`, `damage_apply_to_shield`, `object_start_shield_overcharge` in [damage.cpp](../src/weapons/damage.cpp) |
| Skulls (campaign modifiers) | | [`campaign_modifier_is_active`](../include/game_rules/hud_messages.h) |
| Split screen | | [`split_screen_choose_grid`](../src/rendering/view_projection_and_weather.cpp) |
| Spoken lines of characters | [From request to playback](../src/ai/speech/README.md#how-it-works) | [`ai_dialogue_request_actor_line`](../src/ai/speech/ai_dialogue_requests.cpp) requests a line. [`vocalization_queues_update`](../src/ai/speech/vocalization_selection.cpp) checks whether a queued line can interrupt. |
| Sword, lunge range and battery | [Aim assist](../src/players/aim_assist.cpp) scales the weapon's [`shot_range`](../include/weapons/weapon_definition.h). | [`player_perform_action_requests`](../src/players/player_lifecycle.cpp) tests for full aim and a distance over 0.9 world units. [`biped_lunge_step`](../src/characters/biped_lunge_and_ragdoll.cpp) moves the attacker. See [`weapon_drain_battery_on_kill`](../src/weapons/weapons.cpp) for campaign kills. |
| System Link, finding a game | [Finding games](notes/finding_games.md) | [`system_link_search_update`](../src/network/session_search_lists.cpp) and [`network_message_answer_search`](../src/network/session_message_dispatch.cpp) |
| System Link, who decides whether a shot hits | [How a bullet hits](../src/weapons/README.md#how-does-a-bullet-hit) | [`game_variant_get_simulation_kind`](../src/network/session_states.cpp) selects distributed play for the seven multiplayer game types it lists. The host applies impact damage in [`projectile_resolve_collision`](../src/weapons/projectiles.cpp). |
| Tag, where to find its layout | [Records in a map](READING_THE_SOURCE.md#tags) | The [group code](../include/maps/tag_groups.h) tells you which layout to use. For a weapon (`weap`), see [`s_weapon_definition`](../include/weapons/weapon_definition.h). |
| Teleporter | | [`teleporter_update`](../src/game_rules/teleporters.cpp) |
| Text, languages and fonts | [From words to letters](../src/menus_and_screens/text/README.md#how-it-works) | [`localized_text_copy`](../src/menus_and_screens/text/localized_string_tables.cpp) finds the translation. [`text_draw_string`](../src/rendering/render_device.cpp) draws it. |
| Tick, the order of game and object updates | [From input to the picture](../src/main/README.md) and [the object tick](notes/object_tick.md) | [`main_loop_run_frame`](../src/main/main_loop_frame.cpp) runs zero or more ticks. See `game_loop_tick` and `game_loop_tick_update` in [game_loop.cpp](../src/main/game_loop.cpp). |
| Voice chat, who hears whom | | `voice_player_settings_choose_route`, `voice_player_settings_update_proximity` in [network_voice.cpp](../src/sound/network_voice.cpp) |
| Weapon lock and rocket guidance | [Flight](../src/weapons/README.md#how-does-a-bullet-hit) | [`unit_get_lock_on_target`](../src/weapons/weapon_target_lock.cpp) checks the lock. [`weapon_barrel_create_projectiles`](../src/weapons/weapons.cpp) assigns the target. [`projectile_advance_flight`](../src/weapons/projectiles.cpp) decides when to steer. |
| Weapons that enemies drop | [The end](notes/damage_and_shields.md#the-end) | `unit_on_death` handles the weapons already carried. `unit_remove_weapon_from_slot` in [unit_object_type.cpp](../src/characters/unit_object_type.cpp) can discard one. [`actor_remove_and_adjust_drops`](../src/ai/actor_lifecycle.cpp) can change the ammunition left. |
| Zoom | | [`unit_can_zoom`](../src/characters/unit_object_type.cpp), [`weapon_get_next_zoom_level`](../src/weapons/weapons.cpp) |

For other subjects, [find a function or header](READING_THE_SOURCE.md#where-to-start) or [look up a record](READING_THE_SOURCE.md#records).

## Guides

- [Start here](START_HERE.md) covers a first contribution. See [what to run for comments or code](../CONTRIBUTING.md#working).
- [Make a mod in a fork](MODDING.md) and [use the source in your own project](USING_THE_SOURCE.md) are for work outside this repository.
- [Recompiling](RECOMPILING.md) explains the whole game build and its remaining gaps.
- [Native port](../port/README.md) covers building and running the game on Windows, Linux, Android and the Mac.
- [Decompiling](DECOMPILING.md) covers [adding or splitting a file](DECOMPILING.md#steps) and [how to rename a function](DECOMPILING.md#naming-and-readability).
- [Matching with lanes](MATCHING_WITH_LANES.md) shows how to divide near misses among agents, score variants and check for lost matches.
- [ByteMatch](DECOMP_DEV.md) explains how the inventory becomes a progress report.
- [Post-mortem](POSTMORTEM.md) describes how the last functions came to match.

[Following old names and paths](READING_THE_SOURCE.md#where-to-start) covers [renames](RENAMES.tsv), [moves](FOLDERS.tsv) and comparing revisions.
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
- [Walking and jumping](notes/walking.md) · How an AI character follows a path and jumps over obstacles.
- [Footsteps](notes/footsteps.md) · How animation frames, speed and blending select an effect.
- [Player input and unit actions](notes/actions.md) · How one press is consumed and how an action continues.
- [Creature death](notes/creature_death.md) · Why a lethal hit can leave a countdown.
- [Recorded animation playback](notes/recorded_animation.md) · How two formats encode the delay before an event.

## Objects

- [The object tick](notes/object_tick.md) · Why carriers update before riders and some objects wait.
- [Object storage and debris](notes/object_memory.md) · When objects move in memory and how cleanup decides to continue.
- [Object positions and parents](notes/object_positions.md) · How to find a world transform, velocity or nearby object.
- [Damage and shields](notes/damage_and_shields.md) · How a hit goes through the shield to the body, and when a shield fills up again.
- [Crates and equipment](notes/crates_and_pickups.md) · How crates apply phantom forces, how equipment is placed and where a pickup sound comes from.
- [Switches and light fixtures](notes/devices.md) · What a touch requests and what a fixture copies from the map.
- [From trigger to projectile](notes/weapons.md) · Why spending ammunition and spawning a shot are separate.
- [Flags and bombs](notes/flags_and_bombs.md) · When an objective returns and which players see a warning.
- [Multiplayer results](notes/multiplayer_results.md) · Why player views start four bytes into the entries array.

## Physics

- [The game calls the library](../src/physics/physlib_world_step.cpp) · [One step of the physics world](../src/physics_library/dynamics/README.md#how-it-works) · How the library finds contacts and moves bodies.
- [Points in air and water](notes/bouncing_points.md) · How drag, buoyancy and bounces share a time step.
- [Antennas](notes/antennas.md) · How a chain follows a marker and why it normally stops after four updates.
- [Cloth](notes/cloth.md) · How pins, links and wind shape a hanging surface.
- [Rigid bodies and joints](notes/joints.md) · How the game chooses a main body and when a joint to the world clears that choice.
- [From bodies to animation nodes](notes/poses_from_bodies.md) · Which parts of a pose physics can replace.
- [Contact impacts](notes/impacts.md) · Why two moving bodies can touch at speed without an impact.
- [Wheels and hover points](notes/wheels_and_hover_points.md) · How ground forces affect grip, engine load and the parking brake.

## Rendering

- [How the game draws a view](../src/rendering/README.md#how-it-works) and [how the port draws a frame](../port/graphics/README.md#how-a-frame-is-drawn).
- [Water and mirror images](../src/rendering/README.md#sky-water-and-lens-flares) · Where reflection and refraction come from.
- [Axes and bounds](notes/axes_and_bounds.md) · How to read a rotation and enumerate the edges of a box.
- [Rotating directional lighting](notes/lighting_rotation.md) · How a rotation acts on each band of spherical harmonics.
- [Light and color at a surface](notes/surface_lighting.md) · Which samples are usable and when the game tries another ray.
- [Attached lights and liquid arcs](notes/lights_and_arcs.md) · How a marker drives a light or a strip of sprites.
- [Depth fading](notes/depth_ramp.md) · How sprites, fog and weather map depth to a fade.
- [Shattering a surface](notes/shattering.md) · How one hit spreads particles across neighboring faces.
- [Decal placement](notes/decals.md) · How the game chooses a projection and clips it across faces.
- [Contrail ribbons](notes/contrails.md) · How shader fields control sampling and which transform ribbons use.

## Sound

- [From a recording to the device](../src/sound/README.md#how-it-works) and [from the mixer to the speakers](../port/sound/README.md#how-it-works).
- [Hearing a shot through a wall](../src/sound/sound_transmission_and_effects.cpp) · `sound_listener_test_voice_obstruction` accounts for walls and doors.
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
