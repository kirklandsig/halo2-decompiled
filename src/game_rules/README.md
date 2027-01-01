# The rules of a match and of the campaign

A multiplayer match has one or more rounds. Its game type, such as Slayer or Capture the Flag, decides what earns a point. A class
called a game engine holds the rules of one game type. Capture the Flag and Assault share an engine. All engines share the clock,
the teams and the score table. A variant is the set of options for a match, including the game type, the score to win and the limits
on rounds and lives. In a [distributed network game](../network/simulation/README.md) the host decides what happens and sends
changes to the clients. The campaign has rules of its own here: difficulty, alliances between teams, the
hidden skulls (campaign modifiers) and progress from level to level.

## How it works

### From the menu to the match

1. **Choose the rules.** [`c_saved_variant_menu::handle_item`](../menus_and_screens/variant_selection_screens.cpp)
   loads a variant. To change one lobby setting, [`c_variant_parameter_setting_list::handle_item`](../menus_and_screens/profile_and_variant_screens.cpp)
   calls [`game_variant_set_setting`](game_variant_fields.cpp) to update [`s_game_variant`](../../include/game_rules/game_variant_validation.h).
   Both paths lead to
   [`session_lobby_set_variant`](../menus_and_screens/session_lobby.cpp), which checks the chosen rules.
2. **Send them.** [`network_session_interface_set_variant`](../network/session_local_users.cpp) checks for the lobby leader.
   In [`network_session_parameters_set_game_variant`](../network/network_session_host_and_peers.cpp) the host stores
   the rules in `multiplayer_rules`. A leader on another machine requests the change from the host.
   The [request and the host's update](../network/network_messages_parameters.cpp) use
   [`game_variant_encode` and `game_variant_decode`](../network/network_session_codecs.cpp).
   On the peer [`network_session_merge_parameters_update`](../network/network_session_host_and_peers.cpp) copies the rules.
3. **Start play.** On each machine [`network_session_start_game`](../network/network_session_start_game.cpp)
   copies the rules into the game options. [`game_options_apply`](../main/game_options_defaults.cpp) copies the options
   into the running game and [checks the variant again](game_variant_validation.cpp).

| Variant field | [Field in play](../../include/main/globals.h) | Who uses it in [game_engine_shared_rules.cpp](game_engine_shared_rules.cpp) |
| --- | --- | --- |
| `score_limit` | `score_to_win` | `game_engine_add_player_score` or `game_engine_add_team_score` checks the target |
| `round_time_limit` | `round_time_limit` | `game_engine_update_round_clock` counts down in seconds. Zero sets an untimed round |
| Bit 0 of `rule_flags` | `variant_flags.teams_enabled` | In a team game the host calls `game_engine_refresh_teams` to choose teams and assign bases |

### How a match counts its score

For the target, clock and teams, see [how the lobby sets the rules](#from-the-menu-to-the-match).

1. **A kill.** When a unit (a character or vehicle) dies, [`damage_apply_aftermath`](../weapons/damage.cpp) calls
   [`game_engine_score_unit_death`](multiplayer_score_tracking.cpp) if the death counts for scoring. This function works out
   [who gets the kill and who helped](../../docs/notes/damage_and_shields.md#who-gets-the-kill).
   For a player's death it counts kills, deaths and assists in the score table, `s_statborg`.
   If the unit belonged to a player, [`game_engine_player_death`](game_engine_shared_rules.cpp) calls the game type's
   `on_player_kill`. In Slayer, [`c_kill_scoring_engine::on_player_kill`](game_engine_defaults.cpp) gives a point for a
   credited kill and takes one away for killing a teammate. Slayer skips both if the victim has left.
   The variant can add bonuses and penalties.
2. **An objective.** Each tick, a step of the game's clock, [`game_engine_tick_gameplay`](multiplayer_match_transitions.cpp) calls
   the game type's `update_player` for each player still in the game and then its `update`. In Oddball,
   [`oddball_update_ball`](team_ball_scoring.cpp) gives the carrier a point each second with the ball
   while the round is active and no change of round is pending.
   [`hill_update_scores`](hill_and_territories.cpp) and [`territories_update_scores`](hill_and_territories.cpp) count seconds too.
   [`ctf_award_objective_point`](ctf_assault.cpp) gives the point for a flag brought to a goal or a bomb that explodes at one.
3. **The table.** All these points go through [`game_engine_add_player_score`](game_engine_shared_rules.cpp), which changes the
   player's round score. In team games [`game_engine_add_team_score`](game_engine_shared_rules.cpp) then adds the points to the
   team or, if the variant says so, raises the team to its lowest or highest player score.
   The host sends the [changed rows of the table](../network/simulation/game_engine_entity_definitions.cpp) to the clients.
4. **The end of a round.** Slayer defaults to 25 points. Zero disables the target.
   When a player or team reaches the target, the scoring function calls
   [`game_engine_win_round`](game_engine_shared_rules.cpp). [`game_engine_update_round_clock`](game_engine_shared_rules.cpp)
   calls it when time runs out, including [overtime](game_engine_round_clock.cpp). A sole leader wins. A tie ends in a draw.
   [`game_engine_check_round_survivors`](game_engine_shared_rules.cpp) calls it when too few sides are left in play.
   In a duel, if one player leaves, `game_engine_find_last_side_in_play` sees two player slots but only one side left.
   That ends the match even if [the other machine took over as host](../../docs/notes/joining_games.md#host-election).
   `game_engine_win_round` credits the winner, if any, and checks the limits on rounds played and rounds won.
   If the match ends, [a seven-second countdown starts](../main/game_loop.cpp).
5. **The totals.** After physics, [`game_engine_update_round_transitions`](multiplayer_match_transitions.cpp) handles the
   change of round on the host. If another round follows, the results show for five seconds. Play resumes after one more second.
   [`game_engine_accumulate_round_scores`](multiplayer_score_tracking.cpp) adds the round scores to the match totals before each round
   and at the end of the match. [`game_engine_record_final_scores`](multiplayer_match_transitions.cpp) copies the totals and places
   into the [game results](../../docs/notes/multiplayer_results.md), and [`game_results_finish`](game_results_record_and_updates.cpp) closes them for the report after the game.

### Before and between points

[`game_engine_set_up_for_map`](game_engine_shared_rules.cpp) selects the game engine for a new map and calls `game_engine_refresh_teams`.
[`game_engine_start_game`](game_engine_shared_rules.cpp) starts the first round. A death sets a respawn delay, which
[`game_engine_update_player_respawn`](game_engine_shared_rules.cpp) counts down while the player is in play and the round is active.
[`game_engine_update_respawn_holds`](game_engine_shared_rules.cpp) checks the limit on living players
([`player_respawn_is_queued`](game_engine_respawn_rules.cpp)) and team balance. A hold stops the countdown.
After the first four ticks of a round, each eligible player slot gets one chance to respawn every 32 ticks.
[players](../players/README.md#how-it-works) creates the new body.

### In the campaign

[`game_lookup_difficulty_modifier`](game_difficulty_table.cpp) supplies factors for [firing delays](../ai/actor_firing_patterns.cpp) and [other rules](../../docs/README.md#where-do-i-find-).
[`game_is_team_hostile`](game_allegiances.cpp) tells friend from enemy. When a script reports that the level
is won, [`game_finish`](progress_on_game_finish.cpp) checks for a map ID. If there is one, it [records any advance](../players/player_slot_state.cpp)
on this difficulty for profiles with a file index and requests a save. In either case it then calls
[`campaign_advance_to_next_map`](campaign_level_completion.cpp), which requests the next level, leaves the choice to the
session leader or returns to the menu if there is no next level.

## Where to start

- [game_engine_interface.h](../../include/game_rules/game_engine_interface.h) shows all that a game type can decide.
- [ctf_assault.cpp](ctf_assault.cpp) and the note on [flags and bombs](../../docs/notes/flags_and_bombs.md) show a flag from tick to
  tick.
- [game_variant_validation.h](../../include/game_rules/game_variant_validation.h) shows every option of a variant.
- [game_engine_event_responses.cpp](game_engine_event_responses.cpp) shows how an event becomes a message and a voice.
- [game_engine_scoreboard.cpp](../menus_and_screens/hud/game_engine_scoreboard.cpp) shows the scores on screen, like the rest of
  [menus_and_screens/hud](../menus_and_screens/hud/README.md).
- [checkpoint_sequence.cpp](../saves/checkpoint_sequence.cpp) shows when the campaign saves a checkpoint.

## The files

### The match and its rounds

| File | What it holds |
| --- | --- |
| [game_engine_shared_rules.cpp](game_engine_shared_rules.cpp) [.h](../../include/game_rules/game_engine_shared_rules.h) | Shares teams, rounds, scores, respawns, map items and status messages among all game types |
| [multiplayer_match_transitions.cpp](multiplayer_match_transitions.cpp) [.h](../../include/game_rules/multiplayer_match_transitions.h) | Runs each tick of a match, moves from round to round and records the standings |
| [game_engine_defaults.cpp](game_engine_defaults.cpp) [.h](../../include/game_rules/game_engine_defaults.h) | Supplies default rules, scores Slayer kills and tracks Oddball carriers and markers |
| [game_engine_round_clock.cpp](game_engine_round_clock.cpp) [.h](../../include/game_rules/game_engine_round_clock.h) | Works out the time left in a round and writes a time as text |
| [game_engine_state_queries.cpp](game_engine_state_queries.cpp) [.h](../../include/game_rules/game_engine_state_queries.h) | Checks whether a round is active, uses teams or has an outright leader |
| [game_engine_match_size.cpp](game_engine_match_size.cpp) | Checks whether more than eight players took part last tick |
| [game_engine_authority_transfer.cpp](game_engine_authority_transfer.cpp) [.h](../../include/game_rules/game_engine_authority_transfer.h) | Rebuilds the match's shared records and timers when this machine takes over as host |

### Game types and objectives

| File | What it holds |
| --- | --- |
| [slayer_player_targets.cpp](slayer_player_targets.cpp) | Starts Slayer and reserves a target for each player. Nothing assigns the targets |
| [team_ball_scoring.cpp](team_ball_scoring.cpp) [.h](../../include/game_rules/team_ball_scoring.h) | Awards possession points, counts carrier kills and returns loose balls in Oddball |
| [ctf_assault.cpp](ctf_assault.cpp) [.h](../../include/game_rules/ctf_assault.h) | Runs Capture the Flag and Assault: spawning, returning and detonating items, overtime and markers |
| [ctf_carrier_scoring.cpp](ctf_carrier_scoring.cpp) | Checks flag captures, bomb arming and planting for each carrier |
| [ctf_touch_return.cpp](ctf_touch_return.cpp) | Handles touch returns of friendly flags and enemy bombs, or warns when disabled |
| [ctf_goal_lookup.cpp](ctf_goal_lookup.cpp) [.h](../../include/game_rules/ctf_goal_lookup.h) | Matches either goal marker of a base to its assigned team |
| [hill_game_engine.cpp](hill_game_engine.cpp) | Tracks hill occupants, announces changes of control and moves the hill on schedule |
| [hill_and_territories.cpp](hill_and_territories.cpp) | Defines boundaries, scores control and displays objectives in King of the Hill and Territories |
| [hill_ring_drawing.cpp](hill_ring_drawing.cpp) [.h](../../include/game_rules/hill_ring_drawing.h) | Draws the scrolling band around a hill or bomb site and fades it with distance |
| [juggernaut.cpp](juggernaut.cpp) [.h](../../include/game_rules/juggernaut.h) | Gives the killer the Juggernaut role and awards points for kills in that role |

### Scores, standings and announcements

| File | What it holds |
| --- | --- |
| [multiplayer_score_tracking.cpp](multiplayer_score_tracking.cpp) [.h](../../include/game_rules/multiplayer_score_tracking.h) | Keeps the score table, credits kills, assists and betrayals and adds up round scores |
| [game_engine_standings.cpp](game_engine_standings.cpp) [.h](../../include/game_rules/game_engine_standings.h) | Ranks players and teams and announces who leads. Only the whole match can use kills, deaths and assists to break ties |
| [game_engine_points.cpp](game_engine_points.cpp) [.h](../../include/game_rules/game_engine_points.h) | Reads the team or individual score for points-to-win announcements |
| [game_engine_statistics_access.cpp](game_engine_statistics_access.cpp) [.h](../../include/game_rules/game_engine_statistics_access.h) | Checks which teams ever participated and returns the live score table |
| [game_engine_event_responses.cpp](game_engine_event_responses.cpp) [.h](../../include/game_rules/game_engine_event_responses.h) | Selects messages and sounds according to each player's part in an event |

### Results after the match

| File | What it holds |
| --- | --- |
| [game_results_record_and_updates.cpp](game_results_record_and_updates.cpp) [.h](../../include/game_rules/game_results_record_and_updates.h) | Maintains the roster and statistics, builds and applies snapshot changes and finalizes results |
| [game_results_recording.cpp](game_results_recording.cpp) [.h](../../include/game_rules/game_results_recording.h) | Counts medals and combat statistics and records positions of kills and objective events |
| [game_results_queries.cpp](game_results_queries.cpp) [.h](../../include/game_rules/game_results_queries.h) | Stores scores and standings and supplies final statistics for the postgame report |

### Teams, respawns and equipment

| File | What it holds |
| --- | --- |
| [game_engine_team_lookup.cpp](game_engine_team_lookup.cpp) [.h](../../include/game_rules/game_engine_team_lookup.h) | Finds objectives by slot and cycles through teams that still have players |
| [game_engine_respawn_rules.cpp](game_engine_respawn_rules.cpp) [.h](../../include/game_rules/game_engine_respawn_rules.h) | Checks remaining lives, death order and team limits to decide who can respawn |
| [player_betrayal_limits.cpp](player_betrayal_limits.cpp) [.h](../../include/game_rules/player_betrayal_limits.h) | Tracks attacks on teammates and limits requests to expel players |
| [player_betrayal_prompt.cpp](player_betrayal_prompt.cpp) [.h](../../include/game_rules/player_betrayal_prompt.h) | Remembers who betrayed a player, times the prompt and removes the betrayer's machine |
| [game_engine_player_defaults.cpp](game_engine_player_defaults.cpp) | Supplies normal player speed and the default scoreboard heading for scores |
| [game_engine_player_colors.cpp](game_engine_player_colors.cpp) [.h](../../include/game_rules/game_engine_player_colors.h) | Combines personal and team colors for player units and Territories flags |
| [game_engine_team_color.cpp](game_engine_team_color.cpp) [.h](../../include/game_rules/game_engine_team_color.h) | Looks up a team color and falls back to pink |
| [multiplayer_starting_weapons.cpp](multiplayer_starting_weapons.cpp) [.h](../../include/game_rules/multiplayer_starting_weapons.h) | Gives a new unit its weapons, counts its grenades and picks map items by weight |
| [teleporters.cpp](teleporters.cpp) [.h](../../include/game_rules/teleporters.h) | Pairs entrances with exits, moves players and warns when destinations are blocked |
| [item_abandonment_tests.cpp](item_abandonment_tests.cpp) [.h](../../include/game_rules/item_abandonment_tests.h) | Tells whether a player is coming for an abandoned item or it has fallen out of the level |

### Variants and their menu settings

| File | What it holds |
| --- | --- |
| [game_variant_validation.cpp](game_variant_validation.cpp) [.h](../../include/game_rules/game_variant_validation.h) | Checks rule combinations and replaces invalid variants with Slayer defaults |
| [game_variant_fields.cpp](game_variant_fields.cpp) [.h](../../include/game_rules/game_variant_fields.h) | Maps menu settings to fields and bits in a game variant |
| [game_variant_settings.cpp](game_variant_settings.cpp) [.h](../../include/game_rules/game_variant_settings.h) | Searches the current menu's categories for settings and their available choices |
| [game_variant_presets.cpp](game_variant_presets.cpp) [.h](../../include/game_rules/game_variant_presets.h) | Applies presets over defaults and adds the valid ones to the list of built-in variants |

### Campaign rules and progress

| File | What it holds |
| --- | --- |
| [game_difficulty_table.cpp](game_difficulty_table.cpp) [.h](../../include/game_rules/game_difficulty_table.h) | Looks up the factor that a difficulty applies to damage, vitality, firing delays and more |
| [game_allegiances.cpp](game_allegiances.cpp) [.h](../../include/game_rules/game_allegiances.h) | Keeps alliances between teams, breaks the peace after provocations and tells friends from enemies |
| [hud_messages.cpp](hud_messages.cpp) [.h](../../include/game_rules/hud_messages.h) | Enables a campaign modifier (a skull) once, with a flash, a message and a sound |
| [mission_objectives.cpp](mission_objectives.cpp) [.h](../../include/game_rules/mission_objectives.h) | Tracks five campaign objectives and finds their text for the pause screen |
| [progress_on_game_finish.cpp](progress_on_game_finish.cpp) | Records campaign progress and advances levels or starts the multiplayer finish countdown |
| [campaign_level_completion.cpp](campaign_level_completion.cpp) [.h](../../include/game_rules/campaign_level_completion.h) | Attempts online results upload and prepares the next level or requests the main menu |

### Records and declarations

| File | What it holds |
| --- | --- |
| [game_engine_interface.h](../../include/game_rules/game_engine_interface.h) | Mode callbacks for rounds, players, objectives, scoring, announcements and state updates |
| [multiplayer_mode_classes.h](../../include/game_rules/multiplayer_mode_classes.h) | Shared rules and scoring classes for Slayer, Oddball and King of the Hill |
| [engine_object_definition.h](../../include/game_rules/engine_object_definition.h) | Finds the tags of the flag, the bomb and the ball |
| [ctf_assault_engine.h](../../include/game_rules/ctf_assault_engine.h) | Flag and bomb records and rules for goals, carriers, timers and overtime |
| [hill_polygon_and_scoring.h](../../include/game_rules/hill_polygon_and_scoring.h) | Hill outline of 32 points, with its center and height range, for drawing and scoring |
| [multiplayer_globals.h](../../include/game_rules/multiplayer_globals.h) | Texts, team colors, weapons and announcements that the map file brings along for a match |
| [game_engine_events.h](../../include/game_rules/game_engine_events.h) | Announcement records, event groups and calls to notify players |
| [game_results_object.h](../../include/game_rules/game_results_object.h) | Match recording state, rules, roster, scores, statistics and event history |
| [game_results_snapshot.h](../../include/game_rules/game_results_snapshot.h) | Match snapshots and records of changes sent from host to clients |
