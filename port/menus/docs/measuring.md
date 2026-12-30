# What a step can measure

To check what a gamepad press or a setting does, put one measurement in the
[step's comment](writing_a_path.md). For example, [settings-default.txt](../scripts/settings-default.txt)
puts `{probe default}` on the press that opens the pause screen. Run the script with
`--ready 90`. The runner starts the measurement before sending the press and gives the
result in the [path's table](paths.md#when-a-path-is-called-good).

Use lower-case letters, digits and hyphens for `NAME`. The runner takes only the first
measurement it recognizes in a comment.

## How the runner reads the game

On Linux, `run.py` reads the running game's memory through `/proc/PID/mem`, even for the
Windows program under Wine. The build gives the address of each global. The runner uses
the console's field offsets. `test.py` checks them against the source with Clang.

| What | How often | Where the game keeps it |
| --- | --- | --- |
| the screens on top | every 0.1 s and at each press | the window manager (`g_window_manager`): one screen for each of its windows, with the id its class gives it (`c_ui_screen::screen_id`), a dialog's own id, and the category or setting a variant's page shows |
| the row with the focus | the same, and at every look for 1 s after a d-pad press | the window's focus (`c_channel_window::focus`); a list's rows are the used entries of its data, so the row is right in a list longer than its screen; buttons count among their siblings |
| the read of a press | every 0.01 s | the input globals (`g_input_globals`): how many frames each button of each gamepad has been down; the first frame is the game's read |
| the session | every 0.1 s | the session manager (`g_session_lifecycle_state`): its state, the session's state, the countdown, the machines and players in it |
| the players' records | every 0.1 s | the session's sixteen records: machine, slot, the team and handicap the player's copy asked for and those the host set |
| the signed-in players | every 0.1 s | the four player slots (`g_player_slots`): the profile, the gamepad it belongs to, team and handicap |
| the end of a game | every 0.1 s | the finish countdown (`g_current_game`) and the game's tick count (`g_game_time_globals`) |
| the variants | every 0.1 s, the built-in ones every 5 s | the session's variant, or else the one being edited, and the built-in ones: engine, teams on, a player with no team, team changes allowed |
| the saves | every second | the folders with a save's name on the run's drives; only their number is kept |

A player's record reads `RECORD MACHINE.SLOT TEAM/HANDICAP`. The record, machine and slot
numbers start at 0. `*` marks a player on this copy, `h` one on the host and `l` one on the
leader. In `0 0.0 1/3 *hl | 1 1.0 1>0/0` the second player asked for team 1 and the host
gave it team 0. `none` means no team.

**The guard** stops a run if a campaign screen opens (0xda, 0xd1, 0xb, 0xc), a countdown begins,
the session starts or runs a game, or the screens cannot be read for 20 s.

On the script's `# menus:` line, `--game-start` allows a game to start. The campaign and
unreadable-screen checks still apply. `--game-start --campaign` switches the guard off.
So does `--no-guard` on the `run.py` command line.

## A player's settings

The settings menu has two entries, profiles and game variants. To check that a change survives
a restart, play `settings-changed` then `settings-kept` for a profile, or `variant-every-a`
then `variant-kept-a` for variants. The other group of variants has the same pair ending in `-b`.

For `{probe NAME}` the runner uses the step's gamepad for about twenty seconds. The table gives
the profile's setting, what the runner saw in the level and a verdict of yes or WRONG.
The runner works out the expected values from the profile. `test.py` checks its tables
of look speeds and button layouts against the game's code.

| Setting | Read by | What is measured |
| --- | --- | --- |
| look speed | `player_slot_apply_gamepad_settings`, `player_control_read_gamepad` | the view's fastest turn across and up, against the game's table of ten speeds |
| look inversion | `input_apply_layouts` | the way the view goes as the stick goes up |
| stick layout | `input_apply_layouts` | what each stick axis alone moves: ahead, aside, turn, look |
| button layout | `player_slot_apply_gamepad_settings` | which of the sixteen actions each button alone starts |
| auto level | `player_control_build_action` | whether the view goes back to level during a walk |
| vibration | `input_set_gamepad_rumble` | the highest speed either motor reaches while the weapon fires |
| model, colors, emblem | the player's record | the player's own in the level |
| voice output | `voice_set_port_output` | what the voice keeps for the gamepad |
| subtitles | `cutscene_subtitles_are_wanted` | what the rule gives for this profile alone. In a campaign scene the game considers all signed-in players |
| voice mask, appearing offline | `voice_apply_player_voice_mask`, `player_slot_update_friends_status` | that they are kept; what they change needs a microphone, or friends online |

The button test tries ten buttons against the sixteen actions. It leaves out the d-pad, start
and back. The voice output check passes if voice has not started. The subtitles line
always passes. It says what the profile and the languages call for. To check whether the
game draws subtitles, use `{campaign subtitles}`.

On split screen the runner checks the player whose gamepad makes the step. The other players'
views, movement and buttons must stay still. The runner measures turning in real seconds.

**A variant** needs the same `NAME` at each reading.

- Put `{variant begins NAME}` before the first edit.
- Put `{variant kept NAME}` on the B that saves it. The runner reads the variant before B.
  Change every setting the menus offer for that type. You may leave all three
  [shared pages](screens.md#profiles-and-variants) unchanged together.
- Put `{variant plays NAME}` in the game. The runner compares the settings the menus
  offer for that type with the earlier reading. For a reading from another run it uses
  `settings.json` in the kept saves.

**Vehicles and weapon stations.** `{variant places NAME}` checks the places a map sets aside
for vehicles (kinds 1 to 5) and weapon stations (6 and 7). Settings 0x4c to 0x52 can override
the map's choice for each kind (`c_engine_equipment::choose`). No menu offers 0x50,
the choice for kind 5. The runner checks the overrides.
Where the variant leaves the choice to the map, the runner reports what it found.

Setting 0x4b controls how long an empty place waits (`game_engine_update_map_items`).
0 keeps the map's wait, 1 means never, 2 halves the wait and 3 doubles it. The menu omits 2.

The `respawn` line gives the longest countdowns and when an item appeared or an empty place
started counting down again. The initial wait and the watch each allow 220 real seconds.
For long countdowns `watch_map_places` samples up to 150 seconds and checks the time left.

**To set a value directly**, put `{variant puts SETTING-VALUE}` on the B that saves the
variant. Both numbers are hexadecimal. For example, `{variant puts 4b-2}` writes 2 into
setting 0x4b just before the press. The game then saves, signs and plays the variant.

You can give several pairs separated by spaces. The first pair serves as `NAME` for
later readings in the same run. For example, [rules-two.txt](../scripts/rules-two.txt)
uses `{game holds 10-2}` after a write that begins with `10-2`.

One value outside its range makes `game_variant_validate_or_reset` replace the whole
variant with Slayer's defaults. The tests check the ranges in every script.

**Kept saves.** On the script's `# menus:` line, `--saves-new NAME` deletes the named folder
and starts with empty `u` and `t` drives. The folder is `build/menus/saves/NAME` for the
Linux program and `build/menus/windows/saves/NAME-windows` for the Windows program.
Use `--saves NAME` in the next script to use what the first one left. The runner keeps
the last profile measured on each gamepad and the `{variant kept NAME}` readings in
`settings.json` there. `suite.py` deletes the kept saves at the end.

## How a game ends

[Set `HALO2_PORT_DRIVE_D` and `HALO2_PORT_XBE`](../README.md#running-it), then run these paths.

    python3 port/menus/suite.py 'end-*' 'rules-*' 'campaign-*'

See [The whole set](paths.md#the-whole-set) for how to read the result.

With `--ready` the runner reads rounds, scores, deaths, respawn waits and game endings ten times
a second. Put one request below in a step's comment. `N` is a whole number. The runner sends
the press when the check finishes or its wait runs out.

| In the comment | What is said |
| --- | --- |
| `{game ends WHY}` | At the results, check the reason for the end, the opening page and the rules below. Use `time` for the clock, `score` for the score limit, `left` for too few players or teams and `menu` for end game on the pause screen. |
| `{game holds NAME}` | Check the running game against its variant. If this run has a `kept` or `puts` reading for `NAME`, also compare the menu settings with the last such reading. Without a match this second check is skipped. |
| `{game dies N}` | the runner has the step's player end N of its own lives, with grenades at its feet; where one rolls away down a slope the player walks on and throws the next, and it is given up once they are gone |
| `{game kills N}` | The step's player and the nearest eligible target walk toward each other until the first has made N kills. With opposing teams the target must be an opponent. Try the open map in row 9. |
| `{game strikes N}`, `{game spites N}` | Check the points for N kills by strikes alone. `strikes` targets the leader if another player leads alone. For `spites` the runner picks two players who are not the juggernaut and has one kill the other, whoever made the step. |
| `{game spares N}` | the same with friendly fire off and all players on one team: N seconds of fire do a player of its own team no harm |
| `{game fires N}` | Fire for up to N seconds. Normally the runner stops at the first reload and checks that the reserve fell. For a juggernaut with 0x46 on, it waits for a reload from an empty reserve. |
| `{game runs N}` | the step's player runs for N seconds; the first one asked is the measure for a juggernaut's or a carrier's speed after it |
| `{game hits N}` | Measure N hits that reduce the other player's shields without emptying them. Compare the smallest loss with the first complete measurement of the same kind, allowing for the damage settings. A carrier strikes instead of firing. A carrier or a player in the hill stands still when targeted. |
| `{game stands N}` | the step's player walks into the hill and stands there for N seconds: what every player's score gains meanwhile, by who is in it, and whether this one is hidden |
| `{game drives N}` | the step's player goes to a vehicle near by that stands at its place, walks up to it from one side after another until the game offers it the driver's seat, drives it N units away and leaves it: when the next one comes, and that the old one goes then or stays, as the map asks |
| `{game boards N}` | the step's player, a carrier, does the same N times at the most: whether it comes to drive, or is kept out of the driver's and the gunner's seats, as its type's setting says |
| `{game drops N}`, `{game returns N}` | `drops` takes a flag or bomb into the open, drops it and walks N units away. `returns` goes to the player's own fallen flag or the other side's fallen bomb and stands there for up to N seconds. The runner checks when it goes home. |
| `{game scores N}` | the step's player brings the other side's flag to its own goal: a point, or none in N seconds there |
| `{game primes N}`, `{game plants N}`, `{game arms N}` | The carrier takes the bomb to the other side's goal. `primes` charges it for N seconds, drops it and checks how much charge remains. `plants` checks that the planted bomb has at least N seconds left on its fuse. `arms` waits for the blast and checks that the planter gained N points. |
| `{game extends N}` | the step's player keeps its flag or bomb N seconds past the round's time, lets it fall and walks off: when the round is over |
| `{game marks N}` | Check which flags, bombs and balls have a marker for the step's player. The runner looks for their numbers on the drawing thread's stack for N game seconds, longer if it needs more readings. A visible marker must turn up at least twice. An absent one counts only if the runner has found a marker in this run, even in this step. |
| `{game takes N}` | the step's player goes to the nearest flag, bomb or ball it may take, by a way that led a player of this run there or back if one is known, picks it up and keeps it for N seconds: whether it is hidden as its type's setting says; `{game runs N}` and another player's `{game hits N}` after it are held to the carrier's own settings |
| `{game near N}`, `{game near over}`, `{game round N}` | the step waits until the round clock shows N seconds or fewer, until the game is over, or until round N or a later one goes on, and says what it read then |
| `{game places NAME}` | Compare the sorted places on the results screen with the expected places, regardless of who holds each. Use a game without teams. |
| `{session N}`, `{session N host}`, `{session N guest}` | the step waits until the session has N machines, and this copy is its host, or a guest; the table has the seconds |
| `{page N}` | the results show their page N |
| `{film comes}`, `{film ends BUTTON}`, `{film stays away}` | `comes` lets the [idle film](films.md#the-film-over-an-idle-menu) finish. `ends` stops it with one press, for example `{film ends a-button}`. `stays away` checks that no film opens over this screen. |
| `{campaign WHAT}` | Choose a step below. See [campaign-later.txt](../scripts/campaign-later.txt) for the order of the steps. |

**Campaign steps**

- `{campaign opens N}` makes the first N levels available, from 2 to all of them.
  The runner writes the preceding level into the profile as the last one completed
  on the first difficulty and checks the value it reads back. Check the list itself
  in the next steps.
- `{campaign plays N}` checks the difficulty, 0 to 3, and remembers the level.
  Use it before `{campaign skips}`, which taps A during the opening scene and
  checks that the clock went back or another level began.
- `{campaign subtitles}` checks whether the game draws the spoken lines as the
  signed-in players' profiles and the languages require.
- `{campaign walk}` walks for 60 ticks. `{campaign saved}` waits until five game
  seconds past the last save, or past the start if there is none. `{campaign checkpoint}`
  walks until the game makes a new save. A save since the preceding scene skip counts.
  Each of these steps remembers the level, difficulty, tick and last save.
- After going back to the last save, restarting or resuming a saved game, use
  `{campaign reverted}`, `{campaign restarted}` or `{campaign resumed}` respectively.
  The runner checks the level, difficulty and time against the earlier reading.

**The round clock.** A guest sees the host's clock but counts ticks on its own machine.
For a round that ends on time, if the runner recorded the guest's arrival, it checks
that the clock then showed more than zero and at most the round limit, and ended at
zero or below. Otherwise it checks elapsed ticks against the limit plus extra time.

The table covers some [settings in the menus](screens.md#profiles-and-variants) and the checks that use them.

| Setting | Asked by | What is read |
| --- | --- | --- |
| teams 0x5b, lives 0x10, time 0xa | `game_engine_is_team_game`, `player_is_out_of_lives`, `game_engine_update_round_clock` | the players' teams, the lives left, the round's clock against the level's ticks |
| score limit 0x1 to 0x9 | `game_engine_add_player_score`, `game_engine_add_team_score` | the score needed to win for each game type (0 for no limit) |
| friendly fire 0x18, betrayal 0x1a | `game_engine_damage_scale_between_players`, `game_engine_player_death` | whether teammates can hurt each other and the extra wait for killing one |
| respawn time 0x11 0x12, with the team 0x19 | `game_engine_player_death`, `player_join_team_respawn` | each death's wait: with teams the one of the first of the side that is to come back, or the round's next whole number of waits, or its own |
| most active players 0x5a, even sides 0x6f | `player_respawn_is_queued`, `player_respawn_is_balance_limited`, `game_engine_update_player_respawn` | 0x5a caps active players per side. With even sides, a second cap is the larger of two and the smallest team's size. The lower cap wins. The first to die returns first. The wait counts down only with a place free |
| shields 0x13 and the handicap | `game_engine_get_maximum_shield` | each player's shields as its life begins: 1, none or 3 of them, times 1, 0.75, 0.5 or 0.25 |
| motion sensor 0x14 | `game_engine_player_has_motion_sensor` | what each player's display is told to show |
| camouflage 0x15 | the types' `player_has_bonus` | how far each player is hidden |
| starting weapons 0x59 0x5e, grenades 0x58 | `multiplayer_weapon_from_setting`, `game_engine_give_starting_equipment` | what each player carries |
| weapons on the map 0x53, their wait 0x57 | `game_engine_apply_weapon_set`, `game_engine_update_map_items` | what stands at each of the map's places, against the source's own table of 18 choices |
| grenades, overshields, camouflage on the map 0x56 0x54 0x55 | `game_engine_filter_item_by_options` | Skip places with both allowed and forbidden choices. With the item on, more than half its remaining places must be full. With it off, all must be empty |
| team scoring 0x17 | `game_engine_add_team_score` | the sum, lowest or highest player score. For the last two the game keeps a higher previous score. The check assumes a previous score of zero |
| the first type's points for a death 0x1d 0x1e, bonus points 0x1c; a juggernaut's 0x44 | the types' `on_player_kill` | the score of a player that ended its own lives; the points of a strike (one, one more for the strike, one more for the leader's life); a point less for a life among those who are no juggernaut |
| reset the map 0xb | `game_engine_clear_map_for_round` | whether the things at the map's places are the same ones after a round as before it |
| damage 0x68, damage resistance 0x69 | `game_engine_damage_scale_between_players` | what one shot takes of the other's shields: 1.5 times as much, half as much |
| ties 0xc | `scoreboard_get_player_rank`, by the criteria of `score_criteria` | rounds won first, then points. Ties share a place unless 0xc lets more kills, fewer deaths and more assists break the tie, in that order |
| a carrier's speed 0x2d 0x37 0x40 | the types' `get_player_speed_multiplier` | 0.75, 1 or 1.25 times the base speed, found by dividing the first measured speed by that player's multiplier |
| a carrier's camouflage 0x64 0x6b 0x6e, resistance 0x66 0x6a 0x6d | the types' `player_has_bonus`, asked by `game_engine_update_player_camouflage` and `game_engine_damage_scale_between_players` | how far it is hidden; what one shot takes of its shields: half as much |
| the harm a carrier does 0x2c 0x38 0x41 | the types' `player_has_bonus`, asked by `game_engine_damage_scale_between_players` | what one of its strikes takes of the other's shields: 1.5 times as much at 0 |
| points in the hill 0x26 0x27 | `hill_update_scores` | a point a second for who stands in it: none with 0x26 while two sides do; on a team one player at a time has it, or each with 0x27 |
| who stands in the hill: harm 0x29, resistance 0x2a, camouflage 0x65; a juggernaut's harm 0x45, resistance 0x6c | the types' `player_has_bonus` | what one of its shots takes (1.5 times as much), and one at it (half); how far it is hidden |
| a flag's way home 0x34 0x36, a bomb's 0x5c 0x3d | the types' `on_player_at_objective`, `ctf_objective_update` | whether a touch of the flag's own side, or of the side the bomb is not of, sends it home; the seconds it lies until it goes by itself |
| a point with one's own flag away 0x35 | the types' `update_player` | whether a carrier at its own goal has one |
| a bomb's arming 0x3f, charge 0x61, fuse 0x5f | `update_player`, `on_objective_dropped`, `assault_plant_bomb` | time to arm, charge left after a drop and seconds left on the fuse after planting |
| extra time 0x33 0x3c | the types' `get_round_ticks_remaining`, `ctf_update_overtime_eligibility` | whether the round goes on past its time while somebody has a flag or a bomb or stands near one to take, or a bomb is planted, and ends five seconds after that |
| markers 0x2f 0x3a 0x43 | the types' `draw_player_hud` | whether a marker is drawn over a ball, a flag or a bomb |
| a carrier that drives 0x2e 0x39 0x42 | `weapon_prevents_driver_seat`, `weapon_prevents_gunner_seat` | which seats it gets into, and that it still has what it carries |
| balls 0x2b; flags 0x32; bombs 0x3b | `c_ball_possession_engine::update`, `ctf_slot_is_active` | how many, and whose. Flags and bombs can be neutral or one per side. With one defending team, only it has a flag in Capture the Flag and every other team has a bomb in Assault |
| a juggernaut's speed 0x60 and ammunition 0x46 | the type's `get_player_speed_multiplier`, `game_engine_player_has_infinite_ammunition` | how far it runs in a third of a second; what its weapon has left over once it is loaded again, and that one with 0x46 is loaded with nothing left over |
| hills 0x28; territories 0x4a 0x62 0x63; a juggernaut's own 0x47 0x48 0x49 | each type's own code | the hill's time and how long each hill stood; the number of territories, and the times to make one neutral and to take it; the juggernaut's shields, camouflage and motion sensor |

- **The results** (0x10) open on page 1 for teams and page 2 otherwise.
  After page 6 the list wraps to that opening page.
- **Rounds** (setting 0x0): one, two, four or six, or as many as it takes until a side has won two,
  three or four of them, 32 rounds at most (`game_engine_win_round`). A round that ends with nobody ahead is
  nobody's (`game_engine_get_sole_leader`).
- **The campaign.** The main menu's first entry opens 0xda. It offers a new campaign and
  cooperative play. If there is a saved game, it comes first. A new campaign goes through the
  levels reached so far (0xb) and the difficulty (0xc). The difficulty list opens on the last
  choice made there, even if the saved game has another difficulty.
- **Pause** (0x12) stops the game's ticks. Its five entries are resume, back to the last save,
  restart, settings, and save and quit. Restart and save and quit ask for confirmation.
  Back to the last save restores the last checkpoint or starts the level again if there is none.
  Save and quit keeps that checkpoint or, before the first checkpoint, the moment of the pause
  (`game_state_restore_selected_save`, `game_state_save_to_profile`). It returns to the main menu.
- **Cooperative play** goes through sign-in (0x1e) to a lobby. Its squad settings let you choose
  the level and difficulty or return to a multiplayer lobby. The last pause entry is quit.
  The game keeps the levels reached but saves no position within the level. The first player's
  solo save stays as it was. `campaign-two-saves` expects the title screen after quitting.

## From a press to its screen

From the project root, replace `copy` with [your game folder](../../README.md#run-it).

    python3 port/menus/run.py lobby-settings --data copy --ready 90 --pace 0.15 --times

`--times` needs `--ready SECONDS` and every frame drawn. Leave out `--draw-frames`.

Look for `press to finished screen` in the table. The runner counts from button down to the
first frame presented after the new screen stands still. It needs enough readings before the
next press to time the change. The summary gives the median and the slowest presses, up to ten.

For a slow press, see how many frames went by before the game read it and how many the screen
spent moving. `NAME.frames.tsv` beside the table has the frame readings. `NAME.parts.tsv` has
the graphics device's timings for the parts of a frame.
