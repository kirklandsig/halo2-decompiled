# What a step can measure

To check what a gamepad press or a setting does, put one measurement in the
[step's comment](writing_a_path.md), for example `{probe default}`. Run the script with
`--ready 90`. Before making that step the runner plays the gamepad or waits, reads the game
and gives the result in the [path's table](paths.md#when-a-path-is-called-good).

Use lower-case letters, digits and hyphens for `NAME`. The runner takes only the first
measurement it recognises in a comment.

## How the runner reads the game

A program may read the memory of the programs it started, so run.py reads the game at the addresses
its build gives each global. Offsets are those of the console's layout; the checks hold them to the
source with clang.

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
The game's own code supplies the expected values.

| Setting | Read by | What is measured |
| --- | --- | --- |
| look speed | `player_slot_apply_gamepad_settings`, `player_control_read_gamepad` | the view's fastest turn across and up, against the game's table of ten speeds |
| look inversion | `input_apply_layouts` | the way the view goes as the stick goes up |
| stick layout | `input_apply_layouts` | what each stick axis alone moves: ahead, aside, turn, look |
| button layout | `player_slot_apply_gamepad_settings` | which of the sixteen actions each button alone starts |
| auto level | `player_control_build_action` | whether the view goes back to level during a walk |
| vibration | `input_set_gamepad_rumble` | the two motors' speeds while the weapon fires |
| model, colours, emblem | the player's record | the player's own in the level |
| voice output | `voice_set_port_output` | what the voice keeps for the gamepad |
| subtitles | `cutscene_subtitles_are_wanted` | the answer the game's own rule gives; the game asks it in the campaign's scenes only |
| voice mask, appearing offline | `voice_apply_player_voice_mask`, `player_slot_update_friends_status` | that they are kept; what they change needs a microphone, or friends online |

The button test tries ten buttons against the sixteen actions. It leaves out the d-pad, start
and back. The voice output check can pass before voice starts. To check whether the game draws
subtitles, use `{campaign subtitles}`.

On split screen the runner checks the player whose gamepad makes the step. The other players'
views, movement and buttons must stay still. The runner measures turning in real seconds.

**A variant** needs the same `NAME` at each reading.

- Put `{variant begins NAME}` before the first edit.
- Put `{variant kept NAME}` on the B that saves it. The runner reads the variant before B.
  Every setting must have changed, except that the three shared pages may be left untouched together.
- Put `{variant plays NAME}` in the game. The runner compares every value with the earlier
  reading, using `settings.json` in the kept saves if the reading came from another run.

**Vehicles and weapon stations.** `{variant places NAME}` checks the places a map sets aside
for vehicles (kinds 1 to 5) and weapon stations (6 and 7). Settings 0x4c to 0x52 can override
the map's choice for each kind (`c_engine_equipment::choose`). The runner checks the overrides.
Where the variant leaves the choice to the map, the runner reports what it found.

Setting 0x4b controls how long an empty place waits (`game_engine_update_map_items`).
0 keeps the map's wait, 1 means never, 2 halves the wait and 3 doubles it. The menu omits 2.

The `respawn` line gives the longest countdowns seen and the game seconds at which something
appeared. Where there is nothing to put there, the countdown starts again. The runner records
that too. It watches for at most 220 real seconds. For long countdowns it samples up to 150
real seconds and checks the time left (`watch_map_places`).

**A value that no menu offers** is put in with `{variant puts SETTING-VALUE}`, both in hexadecimal:
`{variant puts 4b-2}` in the comment of the B that saves a variant writes 2 into setting 0x4b of the
variant under edit, right before that press. The game then saves, signs and plays it as any other.
One value outside its setting's range (`game_variant_validate_or_reset`), and the whole variant is
saved with Slayer's defaults; the tests hold every script to those ranges.

**Kept saves.** On the script's `# menus:` line, `--saves-new NAME` deletes the named folder
and starts with empty `u` and `t` drives. On Linux the folder is `build/menus/saves/NAME`.
Use `--saves NAME` in the next script to use what the first one left. The runner keeps its
readings in `settings.json` there. `suite.py` deletes the kept saves at the end.

## How a game ends

    python3 port/menus/suite.py 'end-*' 'rules-*' 'campaign-*'

The runner looks at the running game ten times a second and keeps, for each game that is played, its
rounds, its scores, each death with its wait and the next life, and its end. A step's comment asks
for a verdict, given before the press is made:

| In the comment | What is said |
| --- | --- |
| `{game ends WHY}` | on the results: why the game ended (`time`, `score`, `left`: too few players or teams, `menu`: the pause screen's end game), and whether its rounds, its clock, the waits and the lives went by its variant. A guest's copy shows the host's clock and counts ticks of its own, more or fewer of them as the host or it is the slower one, so there the clock is only held to have run down to 0 |
| `{game holds NAME}` | in the game: whether it shows what its variant sets; with the name of a variant the path made, whether it is that one, value for value |
| `{game dies N}` | the runner has the step's player end N of its own lives, with grenades at its feet; where one rolls away down a slope the player walks on and throws the next, and it is given up once they are gone |
| `{game kills N}` | the runner walks the step's player and the nearest other to each other, straight on and round what is in the way, and the first ends N lives of others (an open map serves best: row 9 of the maps) |
| `{game strikes N}`, `{game spites N}` | the same with strikes only, at the leader if one player leads: what the player has for those lives; one of the two players who are no juggernaut takes the other's |
| `{game spares N}` | the same with friendly fire off and all players on one team: N seconds of fire do a player of its own team no harm |
| `{game fires N}` | the step's player fires for N seconds or until its weapon is loaded again: what is left over goes down by that; a juggernaut's with setting 0x46 until it is loaded with nothing left over |
| `{game runs N}` | the step's player runs for N seconds; the first one asked is the measure for a juggernaut's or a carrier's speed after it |
| `{game hits N}` | the same until N shots have taken something of the other's shields: how much one takes, against the first shot or strike that was measured; a carrier of a flag, a bomb or a ball strikes instead of firing; a carrier, or a player in the hill, stands still while another fires at it |
| `{game stands N}` | the step's player walks into the hill and stands there for N seconds: what every player's score gains meanwhile, by who is in it, and whether this one is hidden |
| `{game drives N}` | the step's player goes to a vehicle near by that stands at its place, walks up to it from one side after another until the game offers it the driver's seat, drives it N units away and leaves it: when the next one comes, and that the old one goes then or stays, as the map asks |
| `{game boards N}` | the step's player, a carrier, does the same N times at the most: whether it comes to drive, or is kept out of the driver's and the gunner's seats, as its type's setting says |
| `{game drops N}`, `{game returns N}` | the step's player takes the flag or the bomb it carries into the open, lets it fall and walks N units away; goes to its own side's flag, or the other side's bomb, where that lies, and stands at it for N seconds: when it goes home |
| `{game scores N}` | the step's player brings the other side's flag to its own goal: a point, or none in N seconds there |
| `{game primes N}`, `{game plants N}`, `{game arms N}` | the step's player arms the bomb it carries at the other side's goal: for N seconds, then it lets it fall and walks off, which shows what is left of the charge; or until it is armed and planted, with N seconds or more left of its fuse for the next steps; or until it is gone off as well, for N points |
| `{game extends N}` | the step's player keeps its flag or bomb N seconds past the round's time, lets it fall and walks off: when the round is over |
| `{game marks N}` | for N seconds, or longer until the runner has looked often enough, which flags, bombs and balls have a marker for the step's player: the game builds each marker's record on its stack as it draws it, and the runner looks for one with the thing's number. An earlier step of the run must have found one, else "none" proves nothing |
| `{game takes N}` | the step's player goes to the nearest flag, bomb or ball it may take, by a way that led a player of this run there or back if one is known, picks it up and keeps it for N seconds: whether it is hidden as its type's setting says; `{game runs N}` and another player's `{game hits N}` after it are held to the carrier's own settings |
| `{game near N}`, `{game near over}`, `{game round N}` | the step waits until the round has N seconds left or fewer, until the game is over, or until round N or a later one goes on, and says what it read then |
| `{game places NAME}` | on the results of a game without teams: whether the players' places are those of the game's own order |
| `{session N}`, `{session N host}`, `{session N guest}` | the step waits until the session has N machines, and this copy is its host, or a guest; the table has the seconds |
| `{page N}` | the results show their page N |
| `{film comes}`, `{film ends BUTTON}`, `{film stays away}` | the runner leaves the film alone that the game opens when nobody presses: whether it opens after the game's own wait, with the music over; that it runs to its last picture, or ends at one press of the step's gamepad; that the music comes back and the screen behind it is as it was. `stays away`: that none comes over this screen in that time |
| `{campaign WHAT}` | `opens N`: makes the list of levels offer the first N, from 2 to all of them: the runner writes the level before the Nth into the player's profile as the last one completed on the first difficulty, which takes hours of play otherwise, and holds what it reads back there to that. The path's next steps show the list itself; `plays N`: a level runs at difficulty N, 0 to 3; `walk`: the player walks for a while, and where the level stands is remembered; `subtitles`: a scene's spoken lines are drawn, or not, as the profiles say; `skips`: A leaves the opening scene out, and the level goes back to where it was as the scene began, or another level runs; `saved`: the step waits until five seconds after the last save the level made by itself, or after its beginning where it has made none; `checkpoint`: the runner walks through the level, by another way after a fall, until the level makes one; `reverted`, `restarted`, `resumed`: the level stands where the pause screen's entry or the main menu's saved game must put it |

What these steps read, and what the game's code asks for:

| Setting | Asked by | What is read |
| --- | --- | --- |
| teams 0x5b, lives 0x10, time 0xa | `game_engine_is_team_game`, `player_is_out_of_lives`, `game_engine_update_round_clock` | the players' teams, the lives left, the round's clock against the level's ticks |
| respawn time 0x11 0x12, with the team 0x19 | `game_engine_player_death`, `player_join_team_respawn` | each death's wait: with teams the one of the first of the side that is to come back, or the round's next whole number of waits, or its own |
| most active players 0x5a, even sides 0x6f | `player_respawn_is_queued`, `player_respawn_is_balance_limited`, `game_engine_update_player_respawn` | how many of a side play at once: so many, of each side with teams; no more than the smallest side has, and two at least. Whoever died first comes in first, and its wait runs only while there is a place for it |
| shields 0x13 and the handicap | `game_engine_get_maximum_shield` | each player's shields as its life begins: 1, none or 3 of them, times 1, 0.75, 0.5 or 0.25 |
| motion sensor 0x14 | `game_engine_player_has_motion_sensor` | what each player's display is told to show |
| camouflage 0x15 | the types' `player_has_bonus` | how far each player is hidden |
| starting weapons 0x59 0x5e, grenades 0x58 | `multiplayer_weapon_from_setting`, `game_engine_give_starting_equipment` | what each player carries |
| weapons on the map 0x53, their wait 0x57 | `game_engine_apply_weapon_set`, `game_engine_update_map_items` | what stands at each of the map's places, against the source's own table of 18 choices |
| grenades, overshields, camouflage on the map 0x56 0x54 0x55 | `game_engine_filter_item_by_options` | whether the places that name one of them are full or empty (what else a place names always stands) |
| team scoring 0x17 | `game_engine_add_team_score` | each team's score against its players': the sum, the least or the most of them |
| the first type's points for a death 0x1d 0x1e, bonus points 0x1c; a juggernaut's 0x44 | the types' `on_player_kill` | the score of a player that ended its own lives; the points of a strike (one, one more for the strike, one more for the leader's life); a point less for a life among those who are no juggernaut |
| reset the map 0xb | `game_engine_clear_map_for_round` | whether the things at the map's places are the same ones after a round as before it |
| damage 0x68, damage resistance 0x69 | `game_engine_damage_scale_between_players` | what one shot takes of the other's shields: 1.5 times as much, half as much |
| ties 0xc | `scoreboard_get_player_rank`, by the criteria of `score_criteria` | the players' places on the results: equal points share one, and with the setting the lives taken, the lives lost and the assists settle it |
| a carrier's speed 0x2d 0x37 0x40 | the types' `get_player_speed_multiplier` | how far it runs in a third of a second: 0.75, 1 or 1.25 times what the run's first player does |
| a carrier's camouflage 0x64 0x6b 0x6e, resistance 0x66 0x6a 0x6d | the types' `player_has_bonus`, asked by `game_engine_update_player_camouflage` and `game_engine_damage_scale_between_players` | how far it is hidden; what one shot takes of its shields: half as much |
| the harm a carrier does 0x2c 0x38 0x41 | the types' `player_has_bonus`, asked by `game_engine_damage_scale_between_players` | what one of its strikes takes of the other's shields: 1.5 times as much at 0 |
| points in the hill 0x26 0x27 | `hill_update_scores` | a point a second for who stands in it: none with 0x26 while two sides do; on a team one player at a time has it, or each with 0x27 |
| who stands in the hill: harm 0x29, resistance 0x2a, camouflage 0x65; a juggernaut's harm 0x45, resistance 0x6c | the types' `player_has_bonus` | what one of its shots takes (1.5 times as much), and one at it (half); how far it is hidden |
| a flag's way home 0x34 0x36, a bomb's 0x5c 0x3d | the types' `on_player_at_objective`, `ctf_objective_update` | whether a touch of the flag's own side, or of the side the bomb is not of, sends it home; the seconds it lies until it goes by itself |
| a point with one's own flag away 0x35 | the types' `update_player` | whether a carrier at its own goal has one |
| a bomb's arming 0x3f, its charge 0x61 | the types' `update_player`, `on_objective_dropped` | how long a carrier stands at the goal until it is armed; what is left of the charge once it falls |
| extra time 0x33 0x3c | the types' `get_round_ticks_remaining`, `ctf_update_overtime_eligibility` | whether the round goes on past its time while somebody has a flag or a bomb or stands near one to take, or a bomb is planted, and ends five seconds after that |
| markers 0x2f 0x3a 0x43 | the types' `draw_player_hud` | whether a marker is drawn over a ball, a flag or a bomb |
| a carrier that drives 0x2e 0x39 0x42 | `weapon_prevents_driver_seat`, `weapon_prevents_gunner_seat` | which seats it gets into, and that it still has what it carries |
| balls 0x2b; flags 0x32; bombs 0x3b | `c_ball_possession_engine::update`, `ctf_slot_is_active` | how many are in the level, and whose: each side's, one side's or nobody's |
| a juggernaut's speed 0x60 and ammunition 0x46 | the type's `get_player_speed_multiplier`, `game_engine_player_has_infinite_ammunition` | how far it runs in a third of a second; what its weapon has left over once it is loaded again, and that one with 0x46 is loaded with nothing left over |
| hills 0x28; territories 0x4a 0x62 0x63; a juggernaut's own 0x47 0x48 0x49 | each type's own code | the hill's time and how long each hill stood; the number of territories, and the times to make one neutral and to take it; the juggernaut's shields, camouflage and motion sensor |

- **The results** (0x10) have six pages in a ring; the first, the teams', only in a game with teams.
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

    python3 port/menus/run.py lobby-settings --ready 90 --pace 0.15 --times

`--times` needs `--ready SECONDS` and every frame drawn. Leave out `--draw-frames`.

Look for `press to finished screen` in the table. The runner counts from button down to the
first frame presented after the new screen stands still. It needs enough readings before the
next press to time the change. The summary gives the median and the slowest presses, up to ten.

For a slow press, see how many frames went by before the game read it and how many the screen
spent moving. `NAME.frames.tsv` beside the table has the frame readings. `NAME.parts.tsv` has
the graphics device's timings for the parts of a frame.
