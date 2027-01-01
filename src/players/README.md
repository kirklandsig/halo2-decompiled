# Players, their controls and what they pick up

A player's record keeps the name, team, settings and timers from one life to the next. The *unit* is the body that the player controls:
a biped (a character on legs) or a vehicle. A player who waits to come back has no unit. A *local user* is one of the four places on
this machine. Each can have a player, a view and a gamepad. A *tick* is one step of the game's clock.

## How it works

1. **Who plays.** At the start of a map, [`game_add_players_from_options`](game_players_setup.cpp) calls
   [`player_create`](player_creation.cpp) for each active slot in the game's options. A map restart keeps the players.
   New players have no unit yet.
2. **Spawning.** Each running tick, [`players_update_spawns_and_actions`](player_lifecycle.cpp) looks for connected players
   who have no unit and have not left.
   [`player_spawn_unit`](player_lifecycle.cpp) can restore a living campaign unit. When it needs a starting place, it calls
   [`player_choose_spawn_location`](player_lifecycle.cpp). In a match it picks the place with room and the highest
   [`spawn_point_score`](player_spawn_influences.cpp) above -1000. In the campaign it picks the first
   place with room. If none has room, PC campaigns with extra players can reuse the first start.
   **After a death** in a match, [game_rules](../game_rules/README.md#before-and-between-points) say who may return, and when. In a
   cooperative campaign, [`players_update_respawn_countdown`](player_lifecycle.cpp) tries to bring a player back beside a teammate.
   If everyone dies, the game starts a countdown to [go back to a checkpoint](../saves/README.md#how-a-revert-works).
   Without a usable checkpoint it restarts the level. One death is enough on the
   hardest difficulty or when a [campaign modifier disables cooperative respawns](../main/game_loop.cpp).
3. **Input, once a frame.** [`input_update_all`](input_gamepads.cpp) reads the gamepads.
   [`player_control_submit_local_actions`](player_control_action_submission.cpp) calls
   [`player_control_build_action`](player_control_action_builder.cpp) to fill one `s_player_action` for each local user with a player:
   movement, view angles, buttons, weapons and [the object in reach](player_interaction.cpp) for the [HUD prompt](../menus_and_screens/hud/README.md#how-it-works).
4. **Actions, once a tick.** [`player_perform_action_requests`](player_lifecycle.cpp) carries out single requests, such as using
   something, a melee attack or a grenade. [`player_apply_unit_controls`](player_interaction.cpp) hands the rest to the unit.
5. **Falling out of the level.** [`players_late_update`](player_lifecycle.cpp) checks
   [`object_root_is_outside_world`](../characters/unit_object_type.cpp) every 16 ticks, then every tick while outside.
   When consecutive outside checks exceed half a second in ticks, it wakes the unit for
   [`object_advance_timers`](../weapons/damage.cpp) to handle the death request. Distributed clients skip this check.
6. **Regrouping.** [`players_late_update`](player_lifecycle.cpp) can request a [section switch](../maps/README.md#loading-as-you-walk)
   when the player enters a region marked in the level.
   [`players_relocate_after_bsp_load`](player_creation.cpp) can then [move partners](player_relocation.cpp) to a flag or near the player who entered it.
7. **Picking up.** The same late update calls
   [`player_touch_nearby_items`](player_interaction.cpp). A unit unattached to any other object can collect ammunition, grenades,
   power-ups and weapons by touch. This can add a primary weapon but never swaps one. It can put away or drop the weapon in the
   other hand. To swap, the player holds the use button for the primary hand or the switch button for the other hand
   ([`player_interaction_pick_up_weapon`](player_interaction.cpp)).

### How does a player's jump work?

1. [`input_apply_layouts`](input_gamepad_mapping.cpp) finds the button that the player's layout gives to `_gamepad_action_jump`.
   The defaults in [input_gamepad_preferences.cpp](input_gamepad_preferences.cpp) make that button A.
2. While it is down, [`player_control_read_gamepad`](player_control_gamepad_input.cpp) sets `_input_jump_bit`.
   If the button is down during a cutscene, the player must release it and press it again to jump.
3. Unless input is blocked, [`player_control_build_action`](player_control_action_builder.cpp) puts the bit into the action.
   [`player_control_submit_local_actions`](player_control_action_submission.cpp) passes it to the running simulation.
   Follow the action [in solo play](../network/simulation/README.md#from-a-frame-to-a-tick-in-solo-play)
   or [in a distributed game](../network/simulation/README.md#in-a-distributed-game).
4. With full control of an active unit, [`players_update_spawns_and_actions`](player_lifecycle.cpp) passes it through
   [`player_apply_unit_controls`](player_interaction.cpp) to
   [`unit_apply_control_state`](../characters/unit_object_type.cpp), which copies it to the unit's `input_buttons`.
5. After physics, [`biped_update_jump_control`](../characters/bipeds.cpp) checks the bit and decides whether the biped can jump.
   In `bipeds.cpp` the same field is called `control_flags`.
   [Characters](../characters/README.md#how-does-a-players-jump-work) tells the rest, up to the landing.

## Where to start

- [player_lifecycle.cpp](player_lifecycle.cpp) shows what a tick does for each player. Its first comment lists the functions by subject.
- [player_interaction.cpp](player_interaction.cpp) and [player_interaction.h](../../include/players/player_interaction.h) show what a
  player can use, take or enter.
- [player_control_gamepad_input.cpp](player_control_gamepad_input.cpp) adjusts turn speed for zoom and applies aim slowdown and tracking.
- [aim_assist.cpp](aim_assist.cpp) shows how the game chooses a target, measures its motion and adjusts a shot.
- [player_datum.h](../../include/players/player_datum.h) shows what the game keeps in a player's record.

The view goes on in [cameras](../cameras/README.md), the body in [characters](../characters/README.md).
The note on [player input and unit actions](../../docs/notes/actions.md) explains which request uses up which button.

## The files

### Players and their units

| File | What it holds |
| --- | --- |
| [player_lifecycle.cpp](player_lifecycle.cpp) [.h](../../include/players/player_lifecycle.h) | Binds players to units and controllers, handles spawns and actions. `players_late_update` checks the world boundary and section triggers |
| [game_players_setup.cpp](game_players_setup.cpp) [.h](../../include/players/game_players_setup.h) | Creates players from map options and restores hint progress from local profiles |
| [player_creation.cpp](player_creation.cpp) [.h](../../include/players/player_creation.h) | Creates and restores players. `players_relocate_after_bsp_load` picks a regroup point after a section switch |
| [local_player_lookup.cpp](local_player_lookup.cpp) [.h](../../include/players/local_player_lookup.h) | Checks whether a local user has a player and returns the player index |
| [player_queries.cpp](player_queries.cpp) [.h](../../include/players/player_queries.h) | Walks over the players, finds a carried flag, bomb or ball and announces how many points are left to win |
| [player_configuration_checks.cpp](player_configuration_checks.cpp) [.h](../../include/players/player_configuration_checks.h) | Checks colors, models and emblems, formats player identities and resets session settings |
| [player_team_colors.cpp](player_team_colors.cpp) [.h](../../include/players/player_team_colors.h) | Combines team and profile colors and chooses names that distinguish players |

### Spawning and moving between levels

| File | What it holds |
| --- | --- |
| [player_spawn_influences.cpp](player_spawn_influences.cpp) [.h](../../include/players/player_spawn_influences.h) | Scores multiplayer spawn points using nearby threats, teammates, map zones and game rules |
| [player_relocation.cpp](player_relocation.cpp) [.h](../../include/players/player_relocation.h) | `player_relocate_on_bsp_switch` tries to place partners at the [regroup point](player_creation.cpp) and can reserve displaced units for another spawn |
| [game_options_players.cpp](game_options_players.cpp) [.h](../../include/players/game_options_players.h) | Copies the roster and machine assignments into the next campaign level's options |
| [campaign_players.cpp](campaign_players.cpp) [.h](../../include/players/campaign_players.h) | Lets three or four players share a campaign made for two (PC version only) |

### From input to action

| File | What it holds |
| --- | --- |
| [player_control_action_submission.cpp](player_control_action_submission.cpp) [.h](../../include/players/player_control_action_submission.h) | Collects local actions and submits them with a mask of occupied user slots |
| [player_control_action_builder.cpp](player_control_action_builder.cpp) [.h](../../include/players/player_control_action_builder.h) | Combines gamepad input, aim, equipment choices and targets into the player's next action |
| [player_control_gamepad_input.cpp](player_control_gamepad_input.cpp) [.h](../../include/players/player_control_gamepad_input.h) | Converts sticks, triggers and buttons into movement, assisted aim and action requests |
| [player_control_view.cpp](player_control_view.cpp) [.h](../../include/players/player_control_view.h) | Keeps each local user's view angles and zoom, limits turns and lets scripts block input |
| [player_control_allocation.cpp](player_control_allocation.cpp) [.h](../../include/players/player_control_allocation.h) | Reserves game state memory for local controls before the first map loads |
| [aim_assist.cpp](aim_assist.cpp) [.h](../../include/players/aim_assist.h) | Rates targets, measures relative motion and bends shots toward them |
| [mouse_aim.h](../../include/players/mouse_aim.h) | Keeps aim assist off the shots of a player with a mouse (PC version only) |
| [player_on_foot.cpp](player_on_foot.cpp) [.h](../../include/players/player_on_foot.h) | Tests whether the player's biped is on foot, in walking mode and counted as on the ground |

### Using objects and picking up items

| File | What it holds |
| --- | --- |
| [player_interaction.cpp](player_interaction.cpp) [.h](../../include/players/player_interaction.h) | Finds what a player can use, picks up items and hands the controls to the unit |
| [player_powerup_time.cpp](player_powerup_time.cpp) [.h](../../include/players/player_powerup_time.h) | Extends timed power-ups and prevents camouflaged players from collecting more camouflage |
| [player_timed_effects.cpp](player_timed_effects.cpp) [.h](../../include/players/player_timed_effects.h) | Counts down power-ups and starts the camouflage fade when its timer expires |

### Gamepads and vibration

| File | What it holds |
| --- | --- |
| [input_gamepads.cpp](input_gamepads.cpp) [.h](../../include/players/input_gamepads.h) | Reads gamepads, times held buttons, sends rumble and finds memory cards' drives |
| [input_gamepad_mapping.cpp](input_gamepad_mapping.cpp) [.h](../../include/players/input_gamepad_mapping.h) | Maps buttons, triggers and sticks to actions using each player's control layout |
| [input_gamepad_preferences.cpp](input_gamepad_preferences.cpp) [.h](../../include/players/input_gamepad_preferences.h) | Sets defaults, identifies flight controls and can stop movies when gamepads change |
| [player_input_lifecycle.cpp](player_input_lifecycle.cpp) [.h](../../include/players/player_input_lifecycle.h) | Sets up the four gamepad states at startup and clears them at shutdown |
| [gamepad_rumble.cpp](gamepad_rumble.cpp) [.h](../../include/players/gamepad_rumble.h) | Combines each player's motor levels and timed effects with shared camera shake |
| [gamepad_change_grace.h](../../include/players/gamepad_change_grace.h) | Start time in milliseconds of the grace period before a gamepad change may end a movie |

### Local slots and profiles

| File | What it holds |
| --- | --- |
| [player_slots.cpp](player_slots.cpp) [.h](../../include/players/player_slots.h) | Constructs and resets controller slots, looks up users and stores profile changes |
| [player_slot_get.cpp](player_slot_get.cpp) | Constructs the four controllers' slots at startup and returns one by its index |
| [player_slot_iterator.cpp](player_slot_iterator.cpp) | Steps through the four local player slots in order |
| [player_slot_state.cpp](player_slot_state.cpp) [.h](../../include/players/player_slot_state.h) | Keeps profiles and accounts, records [campaign progress](../saves/README.md#profiles-and-variants) and handles menu input and missing controllers |
| [player_slots_update.cpp](player_slots_update.cpp) [.h](../../include/players/player_slots_update.h) | Dispatches queued or fresh menu input and checks devices, friends and clan membership |
| [local_user_identity.cpp](local_user_identity.cpp) | Builds a local identity from the machine address and slot number |

### Records and declarations

| File | What it holds |
| --- | --- |
| [player_datum.h](../../include/players/player_datum.h) | Player records for identity, settings, units, respawns, targets, power-ups and shot credit |
| [player_action.h](../../include/players/player_action.h) | One tick of movement, aim, button presses, weapon choices and interaction targets |
| [local_players.h](../../include/players/local_players.h) | Tests whether a local user slot has a player |
| [player_slot_online_status.h](../../include/players/player_slot_online_status.h) | Calls to copy a player's online account and entry in a clan |
| [gamepad_buttons.h](../../include/players/gamepad_buttons.h) | Button and trigger numbers in the order the input system stores them |
| [gamepad_preferences.h](../../include/players/gamepad_preferences.h) | Controller settings for button assignments, stick layouts, look speed and inversion |
