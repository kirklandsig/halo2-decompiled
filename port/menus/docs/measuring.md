# What a step can measure

A step of a script can ask for a measurement in braces in its comment. The runner then plays the gamepad by itself or
waits, reads what came of it from the running game, and says yes or WRONG in the table.

## How the runner reads the game

A program may read the memory of the programs it started, so run.py reads the game at the addresses
its build gives each global. Offsets are those of the console's layout; the checks hold them to the
source with clang.

| What | How often | Where the game keeps it |
| --- | --- | --- |
| the screens on top | every 0.1 s and at each press | the window manager (`g_window_manager`): one screen for each of its windows, with the id its class gives it (`c_ui_screen::screen_id`), a dialog's own id, and the category or setting a variant's page shows |
| the row with the focus | the same, and at every look for 1 s after a d-pad press | the window's focus (`c_window_channel::focus`); a list's rows are the used entries of its data, so the row is right in a list longer than its screen; buttons count among their siblings |
| the read of a press | every 0.01 s | the input globals (`g_input_globals`): how many frames each button of each gamepad has been down; the first frame is the game's read |
| the session | every 0.1 s | the session manager (`g_session_lifecycle_state`): its state, the session's state, the countdown, the machines and players in it |
| the players' records | every 0.1 s | the session's sixteen records: machine, slot, the team and handicap the player's copy asked for and those the host set |
| the signed-in players | every 0.1 s | the four player slots (`g_player_slots`): the profile, the gamepad it belongs to, team and handicap |
| the end of a game | every 0.1 s | the finish countdown (`g_current_game`) and the game's tick count (`g_game_time_globals`) |
| the variants | at each change | the session's variant, the one being edited, and the built-in ones: engine, teams on, team changes allowed |
| the saves | every second | the folders with a save's name on the run's drives; only their number is kept |

In a table a player's record reads `RECORD MACHINE.SLOT TEAM/HANDICAP`, with `*` for this copy's own
player, `h` for the host's and `l` for the leader's, and `ASKED>SET` where the host set another
value than was asked for: `0 0.0 1/3 *hl | 1 1.0 0/0`.

**The guard** stops a run the moment a campaign screen opens (0xda, 0xd1, 0xb, 0xc), the moment a
lobby is asked to start a game (the session's countdown, which comes 10 s or more before any level),
and when the screens cannot be read for 20 s. With `--game-start` only the first and the last hold.

## A player's settings

Two pages of the settings hold everything a player can set: the profiles and the game variants.
(There is no page for the display or the volume.) The `settings-*` and `variant-*` paths change
them, start a level, and start the program again on the saves they left.

**A measurement** is asked for in a step's comment. Before the step with `{probe NAME}` the runner
plays that step's gamepad by itself for some twenty seconds and reads what came of it. The table
says of each setting what the profile asks, what the level showed, and yes or WRONG. What a setting
should do comes from the game's own code:

| Setting | Read by | What is measured |
| --- | --- | --- |
| look speed | `player_slot_apply_gamepad_settings`, `player_control_read_gamepad` | the view's fastest turn across and up, against the game's table of ten speeds |
| look inversion | `input_apply_layouts` | the way the view goes as the stick goes up |
| stick layout | `input_apply_layouts` | what each stick axis alone moves: ahead, aside, turn, look |
| button layout | `player_slot_apply_gamepad_settings` | which of the sixteen actions each button alone starts |
| auto level | `player_control_build_action` | whether the view goes back to level during a walk |
| vibration | `input_set_gamepad_rumble` | the two motors' speeds while the weapon fires |
| model, colours, emblem | the player's record | the player's own in the level |
| voice output | `voice_set_port_state` | what the voice keeps for the gamepad |
| subtitles | `cutscene_subtitles_are_wanted` | the answer the game's own rule gives; the game asks it in the campaign's scenes only |
| voice mask, appearing offline | `voice_apply_player_voice_mask`, `player_slot_update_friends_status` | that they are kept; what they change needs a microphone, or friends online |

With several players on one screen the measured player is the one whose gamepad makes the step, and
nobody else's view, walk or buttons may stir meanwhile. The view turns by real seconds, not by ticks.

**A variant** is read three times: `{variant begins NAME}` as its editing screen opens, `{variant
kept NAME}` as it is saved (every setting of the pages played must have another value), and
`{variant plays NAME}` in the game, where the running variant must be the saved one, value for
value.

**The places for vehicles** are watched with `{variant places NAME}`. A map says what stands at each
place and how many seconds an empty one waits. Settings 0x4c to 0x52 choose instead of the map for the
places of kinds 1 to 7 (`c_engine_equipment::choose`), and 0x4b changes the wait
(`game_engine_update_map_items`): never, half as long, twice as long. The menu lists three values, the
map's own, twice as long and never; half as long is in no menu and in none of the 39 built-in
variants, so no player can choose it. The table says for each kind whether what stands there is what
was asked for, and in the line `respawn` whether every empty place's wait is, and after how many
seconds of the game each wait ran out. A place is empty from the start where neither the map nor the
variant names a vehicle for it: when its wait runs out the game places nothing and begins the wait
again (`game_engine_create_map_item`), so there the setting shows in the seconds only. The watch lasts
until every wait has run out, 220 s at most; a wait longer than 150 s is judged by what is left of it.

**A value that no menu offers** is put in with `{variant puts SETTING-VALUE}`, both in hexadecimal:
`{variant puts 4b-2}` in the comment of the B that saves a variant writes 2 into setting 0x4b of the
variant under edit, right before that press. The game then saves, signs and plays it as any other.
One value outside its setting's range (`game_variant_validate_or_reset`), and the whole variant is
saved with the game's defaults; the tests hold every script to those ranges.

**Kept saves.** `--saves-new NAME` keeps the two drives the game saves on in `build/menus/saves/NAME`,
empty at first; `--saves NAME` starts a run on them. suite.py deletes them at the end.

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
| `{game spares N}` | the same with friendly fire off: N seconds of fire do a player of its own team no harm |
| `{game fires N}` | the step's player fires for N seconds or until its weapon is loaded again: what is left over goes down by that; a juggernaut's with setting 0x46 until it is loaded with nothing left over |
| `{game runs N}` | the step's player runs for N seconds; the first one asked is the measure for a juggernaut's speed after it |
| `{game hits N}` | the same until N shots have taken something of the other's shields: how much one takes, against the first time it was asked; a carrier of a flag, a bomb or a ball strikes instead of firing, and stands still while another fires at it |
| `{game stands N}` | the step's player walks into the hill and stands there for N seconds: what every player's score gains meanwhile, by who is in it, and whether this one is hidden |
| `{game drives N}` | the step's player goes to the nearest vehicle on its floor that stands at its place, walks up to it from one side after another until the game offers it the driver's seat, drives it N units away and leaves it: when the next one comes, and that the old one goes then |
| `{game boards N}` | the step's player, a carrier, does the same N times at the most: whether it comes to drive, or is kept out of the driver's and the gunner's seats, as its type's setting says |
| `{game drops N}`, `{game returns N}` | the step's player takes the flag it carries into the open, lets it fall and walks N units away; goes to its own side's flag, or the other side's bomb, where that lies, and stands at it for N seconds: when it goes home |
| `{game scores N}` | the step's player brings the other side's flag to its own goal: a point, or none in N seconds there |
| `{game primes N}`, `{game arms N}` | the step's player arms the bomb it carries at the other side's goal: for N seconds, then it lets it fall and walks off, which shows what is left of the charge; or until it is armed, planted and gone off, for N points |
| `{game extends N}` | the step's player keeps its flag or bomb N seconds past the round's time, lets it fall and walks off: when the round is over |
| `{game marks N}` | for N seconds, which flags, bombs and balls have a marker for the step's player: the game builds each marker's record on its stack as it draws it, and the runner looks for one with the thing's number. The first game of a path must have one, else "none" proves nothing |
| `{game takes N}` | the step's player goes to the nearest flag, bomb or ball it may take, by a way that led a player of this run there or back if one is known, picks it up and keeps it for N seconds: whether it is hidden as its type's setting says; `{game runs N}` and another player's `{game hits N}` after it are held to the carrier's own settings |
| `{game near N}`, `{game near over}`, `{game round N}` | nothing: the step waits until the round has N seconds left, until the game is over, or until its round N goes on |
| `{game places NAME}` | on the results: whether the players' places are those of the game's own order |
| `{session N}`, `{session N host}`, `{session N guest}` | the step waits until the session has N machines, and this copy is its host, or a guest; the table has the seconds |
| `{page N}` | the results show their page N |
| `{film comes}`, `{film ends BUTTON}`, `{film stays away}` | the runner leaves the film alone that the game opens when nobody presses: whether it opens after the game's own wait, with the music over; that it runs to its last picture, or ends at one press of the step's gamepad; that the music comes back and the screen behind it is as it was. `stays away`: that none comes over this screen in that time |
| `{campaign WHAT}` | `plays N`: a level runs at difficulty N; `subtitles`: a scene's spoken lines are drawn, or not, as the profiles say; `skips`: A leaves the opening scene out, and the level goes back to where it was as the scene began, or another level runs; `saved`: the step waits until five seconds after the last save the level made by itself; `checkpoint`: the runner walks through the level, by another way after a fall, until the level makes one; `reverted`, `restarted`, `resumed`: the level stands where the pause screen's entry or the main menu's saved game must put it |

What `{game holds NAME}` reads, and what the game's code asks for:

| Setting | Asked by | What is read |
| --- | --- | --- |
| teams 0x5b, lives 0x10, time 0xa | the type, `game_engine_update_round_clock` | the players' teams, the lives left, the round's clock against the level's ticks |
| respawn time 0x11 0x12, with the team 0x19 | `game_engine_player_death`, `player_join_team_respawn` | each death's wait: with teams the one of the first of the side that is to come back, or the round's next whole number of waits, or its own |
| most active players 0x5a, even sides 0x6f | `player_respawn_is_queued`, `player_respawn_is_balance_limited`, `game_engine_update_player_respawn` | how many of a side play at once: so many, of each side with teams; no more than the smallest side has, and two at least. Whoever died first comes in first, and its wait runs only while there is a place for it |
| shields 0x13 and the handicap | `game_engine_get_maximum_shield` | each player's shields as its life begins: 1, none or 3 of them, times 1, 0.75, 0.5 or 0.25 |
| motion sensor 0x14 | `game_engine_player_has_motion_sensor` | what each player's display is told to show |
| camouflage 0x15 | the types' `player_has_bonus` | how far each player is hidden |
| starting weapons 0x59 0x5e, grenades 0x58 | `multiplayer_weapon_from_setting`, `unit_give_starting_weapons` | what each player carries |
| weapons on the map 0x53, their wait 0x57 | `game_engine_apply_weapon_set`, `game_engine_update_map_items` | what stands at each of the map's places, against the source's own table of 18 choices |
| grenades, overshields, camouflage on the map 0x56 0x54 0x55 | `game_engine_filter_item_by_options` | whether the places that name one of them are full or empty (what else a place names always stands) |
| team scoring 0x17 | `game_engine_add_team_score` | each team's score against its players': the sum, the least or the most of them |
| the first type's points for a death 0x1d 0x1e, bonus points 0x1c; a juggernaut's 0x44 | the types' `on_player_kill` | the score of a player that ended its own lives; the points of a strike (one, one more for the strike, one more for the leader's life); a point less for a life among those who are no juggernaut |
| reset the map 0xb | `game_engine_clear_map_for_round` | whether the things at the map's places are the same ones after a round as before it |
| damage 0x68, damage resistance 0x69 | `game_engine_damage_scale_between_players` | what one shot takes of the other's shields: 1.5 times as much, half as much |
| ties 0xc | `scoreboard_get_player_rank`, by the criteria of `score_criteria` | the players' places on the results: equal points share one, and with the setting the lives taken and lost settle it |
| a carrier's speed 0x2d 0x37 0x40 | the types' `get_player_speed_multiplier` | how far it runs in a third of a second: 0.75, 1 or 1.25 times what the run's first player does |
| a carrier's camouflage 0x64 0x6b 0x6e, resistance 0x66 0x6a 0x6d | the types' `player_has_bonus`, asked by `game_engine_update_player_camouflage` and `game_engine_damage_scale_between_players` | how far it is hidden; what one shot takes of its shields: half as much |
| the harm a carrier does 0x2c 0x38 0x41 | the types' `player_has_bonus`, asked by `game_engine_damage_scale_between_players` | what one of its strikes takes of the other's shields: 1.5 times as much at 0 |
| points in the hill 0x26 0x27 | `hill_update_scores` | a point a second for who stands in it: none with 0x26 while two sides do; on a team one player at a time has it, or each with 0x27 |
| who stands in the hill: harm 0x29, resistance 0x2a, camouflage 0x65; a juggernaut's harm 0x45, resistance 0x6c | the types' `player_has_bonus` | what one of its shots takes (1.5 times as much), and one at it (half); how far it is hidden |
| a flag's way home 0x34 0x36, a bomb's 0x5c 0x3d | the types' `on_player_at_objective`, `ctf_objective_update` | whether a touch of the flag's own side, or of the side the bomb is not of, sends it home; the seconds it lies until it goes by itself |
| a point with one's own flag away 0x35 | the types' `update_player` | whether a carrier at its own goal has one |
| a bomb's arming 0x3f, its charge 0x61 | the types' `update_player`, `on_objective_dropped` | how long a carrier stands at the goal until it is armed; what is left of the charge once it falls |
| extra time 0x33 0x3c | the types' `get_round_ticks_remaining`, `ctf_update_overtime_eligibility` | whether the round goes on past its time while somebody has a flag or a bomb, or stands near one to take, and ends five seconds after that |
| markers 0x2f 0x3a 0x43 | the types' `draw_player_hud` | whether a marker is drawn over a ball, a flag or a bomb |
| a carrier that drives 0x2e 0x39 0x42 | `weapon_prevents_driver_seat`, `weapon_prevents_gunner_seat` | which seats it gets into, and that it still has what it carries |
| balls 0x2b; flags 0x32; bombs 0x3b | `game_engine_find_objective_entry`, `ctf_slot_is_active` | how many are in the level, and whose: each side's, one side's or nobody's |
| a juggernaut's speed 0x60 and ammunition 0x46 | the type's `get_player_speed_multiplier`, `game_engine_player_has_infinite_ammunition` | how far it runs in a third of a second; what its weapon has left over once it is loaded again, and that one with 0x46 is loaded with nothing left over |
| hills 0x28; territories 0x4a 0x62 0x63; a juggernaut's own 0x47 0x48 0x49 | each type's own code | the hill's time and how long each hill stood; the territories' counts; the juggernaut's shields, camouflage and motion sensor |

- **The results** (0x10) have six pages in a ring; the first, the teams', only in a game with teams.
- **Rounds** (setting 0x0): one, two, four or six, or as many as it takes until a side has won two,
  three or four of them, 31 at most (`game_engine_win_round`). A round that ends with nobody ahead is
  nobody's (`game_engine_get_sole_leader`).
- **Ties.** Players with the same points share a place, unless setting 0xc is on (above).
- **The campaign.** The main menu's first entry opens 0xda. Without a saved game it lists a new
  campaign and the cooperative game, with one the saved game first. A new campaign goes through the
  list of levels (0xb, only those reached so far) and the difficulty (0xc, which opens on the one
  chosen there last, whatever the saved game's is) to the level. The cooperative game goes through the
  sign-in (0x1e) to a lobby whose squad settings are the level, the difficulty and the way back to a
  multiplayer lobby. The pause screen (0x12) has five entries: resume, back to the last save, restart,
  the settings, save and quit; the third and the last ask first. The game's ticks stand still under
  it. A level keeps its first save at a place its script names; until then "back to the last save"
  begins the level again (`game_state_restore_last_save`), and "save and quit" keeps the moment the
  pause was asked for (`game_state_save_to_profile`), from which the saved game goes on. Its way out
  leads to the main menu, and to the title after a cooperative game (`main_perform_quit` gives the
  menus another reason then).
- **A cooperative game is never saved** (`main_perform_quit`, `game_state_save_to_profile`): the pause
  screen's last entry is quit, its dialog says that the level's progress is lost, and the saved game
  of the player who started it stays the one it was.

## From a press to its screen

    python3 port/menus/run.py lobby-settings --ready 90 --pace 0.15 --times

The seconds from a press to its picture depend on what else the machine does. `--times` counts what
goes by in between: the frames the game draws until the new screen stands still, how many of them
come before the game reads the press, in how many a screen moves, the processor time of a frame, and
where the frames' time goes (the device's own times of each frame). The table sums all presses up
and has a line for each of the ten slowest; `NAME.frames.tsv` and `NAME.parts.tsv` beside it have
every frame. A press counts from the moment the runner makes it, on both programs.

What it shows:

- **The game's own part is a fixed time.** One screen goes and the next one comes, 250 or 320 ms
  each (some only come, or only go), by the menus' clock and not by frames. A press is read at the
  next frame, and the screen it asks for opens in the update after it. So a change of screen takes
  0.3 to 0.7 s however fast the machine is.
- **No press waits for the disk.** The game's code, its waits for files included, is 4 to 6 % of the
  time. The files a run reads meanwhile are the maps the game copies in the background.
- **The rest is the software renderer.** A frame of the menus takes 260 to 290 ms of processor time,
  nearly all of it on the renderer's threads: the game's own thread has 6 to 15 ms of it. The game
  waits for the renderer for two thirds to four fifths of the time, and decodes the new screen's
  textures itself for 12 to 17 % of it, also those of a screen it had drawn before
  (`port_vk_texture_filled` in port/graphics). A graphics card would take the wait away and not the
  decoding; no path has been played on one.
- **Linux and Windows are alike.** On a quiet machine a press that opens another screen takes 0.8 s at the median, 0.5 s
  of it the animation itself, and a move in a list 0.1 s.
