"""port/online/menu_plans.py: the plans of menu_run.py: which steps a copy's
gamepad takes through the menus. menu_planner.py carries them out."""
from menu_screens import (LOBBY_SCREEN, RESULTS_SCREEN, SESSION_IN_GAME, SESSION_MARK, SESSION_POST_GAME,
                          SESSION_PRE_GAME)

# A plan: the steps a copy's gamepad takes through the menus, each made when
# the copy shows what the step waits for (menu_pad.c presses the buttons).
#   ("press", SCREEN, BUTTON, HOLD): when SCREEN is shown and the screens have
#       not changed for SETTLE seconds, press; then wait for the screens to
#       change, pressing again after CHANGE_WAIT seconds (at most PRESSES
#       presses: the profile screen takes no button for up to 90 s while
#       three copies start together)
#   ("move", SCREEN, BUTTON, HOLD): the same without a change (a move in a list)
#   HOLD None is a tap (menu_pad.c): the button is down for one of the game's
#       reads of the gamepad. A held dpad direction moves again once it has
#       been down 250 ms, so moves in a list are taps.
#   ("after", COPY, SCREEN, SECONDS): wait until copy COPY has shown SCREEN
#       for SECONDS ("=joined": since COPY's "join" step found it joined)
#   ("menu", ITEM): choose the main menu's item ITEM (0 campaign, 1 Xbox
#       Live, 2 split screen, 3 system link, 4 settings): once the main menu
#       has been shown for MENU_SETTLE seconds, a dpad-down (or up) tap for
#       each item from the item in focus, then A. The screen that follows says which item was chosen
#       (MENU_RESULTS); when it is another one (a move the menu did not take
#       yet), B goes back and the choice is made again from there, at most
#       three times.
#   ("expect", SCREEN, ITEM): the screens the last press led to must have
#       SCREEN; when they do not (the main menu's split screen item leads to
#       the same sign-in screen as system link, and then to a lobby without
#       the browser), B goes back until the main menu is alone and the plan
#       makes its main menu choice again, from item ITEM
#   ("join", SCREEN): in the system link browser (SCREEN), the found game
#       under the first item ("Create New Game"): one tap of dpad-down and
#       A, A at the read after the move's, as the browser takes focus back to the first item
#       each time the number of games found changes (network_squad_browser_rebuild_items), and
#       a slow copy's search drops a found game for an update now and then
#       (system_link_search_update: an entry with no reply for 2 s goes). When the
#       copy then reports a key made (XNetCreateKey in the trace: a game of
#       its own), B goes back to the browser and the join is made again, at
#       most JOIN_TRIES times. When the join fails (the main menu comes back
#       with a message), A answers the message and the plan makes its main
#       menu choice and the steps after it again, then joins again; the
#       plan stops at the JOIN_FAILURES-th failed join (--join-failures; 1
#       leaves the first failed join as it is, so the failure
#       shows).
#   ("stay", SECONDS): wait
#   ("after", "*", MARK, SECONDS): the same for every other copy whose plan
#       has a join step (a host with several clients)
#   ("in-game", SECONDS): the copy has been in the game for SECONDS (None:
#       --game-seconds): its session's owner state 3 (Session) and no
#       screen shown
#   ("end-game",): the session's leader ends the game for everyone from the
#       multiplayer pause screen (Planner.end_game_step): a tap
#       of START, the pause list read from the copy's memory (PauseList)
#       and the focus moved onto its end game item a checked tap at a
#       time, A, then the choice dialog read the same way (ChoiceDialog):
#       it must be dialog 0xaf, the end of the game's question, and A goes
#       only with the focus on its first choice (whose callback is
#       session_party_request_game_end). No press is made in a game on a list that could
#       not be read: the pause list's first item quits the game.
#   ("quit-game",): the copy quits the running game from its pause list
#       (--quit COPY): the end-game step's way with the list's
#       first item, quit, and the dialog mp_pause_game_list_choose_quit
#       asks with (one of DIALOG_QUIT), whose first choice is
#       mp_pause_game_quit_confirmed. The step ends when the copy's
#       session is no longer in the game; the copy's history gets the
#       mark "=left".
#   ("results", SECONDS): the post-game statistics screen
#       (c_postgame_statistics_screen) shown for SECONDS, then a tap of B:
#       for the session's leader that is the way back to the lobby
#       (handle_back: session_party_return_to_lobby); the step ends with the lobby shown
#       and the session's owner state 1
#   ("end-if-leader",): the end-game step on a copy that may or may not
#       lead the session (a copy that stays when the host quits a running
#       game: with two or more left the game goes on and one
#       of them leads). START and the pause list read as there; with the
#       end game item in the list the copy leads and ends the game; with
#       none, B closes the pause screen and the step ends. When the game
#       has ended meanwhile (the post-game state), the step has nothing
#       to do.
#   ("results-any", SECONDS): the same on a machine that may or may not
#       lead the session (the copies that stay when the host quits a
#       running game): B after SECONDS; the lobby follows for
#       the session's leader; any other machine is asked whether to leave
#       (dialog 0x98), which the step reads and answers with B, the
#       dialog's second choice, and then waits for the leader's way back
#   ("fight",): once in the map, the copy's player walks to the others and
#       fights them (menu_fight.py's Fighter) until the game ends by its own
#       rules; the step ends with the results shown and the session's owner
#       state 4 (--fight, Planner.fight_step)
#   ("start-if-leader", SECONDS): in the lobby a game came back to, on a
#       copy that may or may not lead the session (one that stayed when the
#       host quit): the copy whose memory says it leads taps A on the
#       lobby's first item SECONDS after the lobby came back, any other
#       waits; the step ends on each with the session in the next game
#       (Planner.start_if_leader_step)
#   ("wait", SCREEN, STATE): until the copy shows SCREEN with its session's
#       owner state STATE (a client's view of the game's end)
#   ("pause-look", SECONDS): after SECONDS more in the game, a tap of
#       START, the pause list read from the copy's memory and noted, then
#       a tap of B, which closes the pause screen
#       (c_mp_pause_game_list_item::handle_event); nothing is chosen (--pause-look:
#       what a joining copy's pause list holds)
#   ("leave-results", SECONDS): a joining copy leaves from the results
#       (--leave COPY): the results shown for SECONDS, a tap of
#       B, which for a machine that does not lead asks with choice dialog
#       0x98; the dialog read from the copy's memory, the focus moved onto
#       its first choice, A; the step ends when the copy's session has
#       left the post-game state and the results are gone. The copy's
#       history gets the mark "=left", and a host's wait for every client
#       ("after" with "*") no longer counts it.
#   ("review", SECONDS): in the lobby after a game, the white button: the
#       last game's results again (c_session_lobby_screen::handle_event, button 5:
#       postgame_lobby_show_last_game_results, while the results have players), the screen read
#       to be that review (ResultsScreen), shown for SECONDS, then B, which
#       there only closes it; the step ends with the lobby alone again
#       (--review)
#   ("make-guests",): on the sign-in screen, --make-guests more gamepads sign
#       in, one after another, each with a new profile: A, the list's "create
#       new profile", START on the name screen, and B on the new profile's edit
#       menu (Planner.guests_step)
#   ("guests",): in the lobby, --guests more gamepads press START, one after
#       another; each takes the item in focus of the list of profiles that
#       opens for it, and the next one's turn comes when the copy's memory has
#       its player in the session (Session.house). A list with no profile in it,
#       which should not come since "Default" is always there, is noted and
#       closed with B, and that guest stays out. The step ends with the mark
#       "=guests" in the copy's history, which a host waits for
#   ("lobby", MAP, TYPE): the leader's lobby: right and A open the squad
#       settings; A on the first item, MAP taps down the list of maps, and A;
#       then A again, one down and A, TYPE taps down the list of game types, A,
#       and A on the type's first variant; left goes back to the start item.
#       It is written out as presses and moves (lobby_steps)
#   ("accounts", WANT, BUTTON, HOLD): the list of accounts
#       (c_gamertag_select_screen): "Don't sign in" (WANT None)
#       or the machine's WANTth account, the focus moved onto it a checked
#       tap at a time (AccountList), then BUTTON as a press (Planner.accounts_step)
#   ("profile",): the title's list of profiles (c_profile_mode_screen), on a
#       new drive or on one a run kept. The game puts "create
#       new profile" first and the drive's saved profiles after it, with
#       its own cached "Default" profile among them (profile_list_rebuild,
#       saved_game_list_by_type's sorted list), and the focus on the profile the
#       global preferences name as the gamepad's last (profile_list_focus_preferred; on
#       the first item when there is none). The step reads the
#       list from the copy's memory (ProfileList) and moves the focus onto
#       the item it wants first (--profile-name, --profile new and kept),
#       a dpad tap at a time, each checked in memory. The step presses A
#       on the item in focus and reads what follows: the name screen
#       (c_virtual_keyboard_screen) for a new profile, where START takes
#       the name the game offers, or no name screen and the list gone for
#       a saved profile, which the game loads and signs in as it is
#       (profile_list_on_selection). Either way the plan goes on with the screen
#       after it. With --profile new a saved profile taken stops the plan
#       (Planner.profile_want). With --profile kept and the name screen (the
#       preferences name no profile of the drive, so the focus was on the
#       first item), the step presses B, which goes back to the title with
#       no name taken, START, and then one move down and A: the first
#       saved profile is the item under "create new profile". It does so
#       once, and only when the drive had a saved profile at the start;
#       otherwise the plan stops at the name screen.
SETTLE = 8.0
CHANGE_WAIT = 30.0
PRESSES = 8
MOVE_WAIT = 6.0
MENU_SETTLE = 20.0
MENU_MOVE_WAIT = 6.0
JOIN_TRIES = 5
JOIN_FAILURES = 5                 # --join-failures, unless it says otherwise
END_WAIT = 12.0                   # the end-game step: seconds before START is tapped again
END_SETTLE = 3.0                  # and the seconds a pause screen or dialog is shown before its list is read
GAME_SECONDS = 60                 # --game-seconds, unless it says otherwise: the "in-game" step's seconds before the pause screen
RESULTS_SECONDS = 20              # the "results" step: the seconds the results are shown before B
QUIT_SECONDS = 20                 # --quit: the seconds in the map before the copy quits from its pause list
QUIT_AFTER = 25                   # when the host quits: the seconds after it before a staying copy opens its pause list
LEADER_SECONDS = 15               # "start-if-leader": the seconds the lobby is back before its leader starts the next game
QUIT_STAGGER = 8                  # and the seconds between the staying copies, there and at their B on the results
PROFILE_NAME = "c_virtual_keyboard_screen"
PROFILE_DIALOGS = ("c_dialog_choice_screen", "c_dialog_ok_screen")
PROFILE_TASK = "c_online_task_screen"    # the sign-in's wait (online_task_screen_open), after A on a profile that remembers an account
PROFILE_TITLE = "c_press_start_screen"
# the profile step's button when nothing changed after a press, by its phase
PROFILE_AGAIN = {"chosen": "a-button", "named": "start-button", "cancel": "b-button", "title": "start-button",
                 "signin-cancel": "a-button", "retitle": "start-button"}
MENU_RESULTS = (("c_campaign_options_dialog", 0), ("c_gamertag_select_screen", 1), ("c_4way_signin_screen", None),
                ("c_settings_screen", 4))
TO_MAIN_MENU = [
    ("press", "c_press_start_screen", "start-button", 3),
    ("profile",),                                                # the list of profiles: a saved one, or a new one and its name
    ("accounts", None, "a-button", 2),                           # the list of accounts: "Don't sign in"
]
TO_SYSTEM_LINK = TO_MAIN_MENU + [
    ("menu", 3),                                                 # system link
    ("press", "c_4way_signin_screen", "a-button", 2),            # sign in / go on
    ("expect", "c_network_squad_browser_screen", 2),
]
# the Xbox Live item with the first of the port's accounts (PORT_ONLINE_ACCOUNTS, listed after "Don't Sign In"): the sign-in task
TO_SIGN_IN = TO_MAIN_MENU + [
    ("menu", 1),                                                 # Xbox Live
    ("accounts", 1, "a-button", 2),                              # the list of accounts: the first account
]
PLANS = {
    "system-link-host": TO_SYSTEM_LINK + [
        ("press", "c_network_squad_browser_screen", "a-button", 2),   # the first item: create a game
        ("after", "client", "=joined", 120),                         # the client's join, then 120 s
        ("stay", 0),
    ],
    "system-link-host-start": TO_SYSTEM_LINK + [
        ("press", "c_network_squad_browser_screen", "a-button", 2),   # the first item: create a game
        ("after", "client", "=joined", 30),                          # the client's join, then 30 s
        ("move", "c_session_lobby_screen", "a-button", 2),           # the lobby's first item: start the game
        ("stay", 600),                                               # (the lobby stays while the map loads)
    ],
    "system-link-join": TO_SYSTEM_LINK + [
        ("after", "host", "c_session_lobby_screen", 20),
        ("join", "c_network_squad_browser_screen"),                  # the host's game
        ("stay", 120),
    ],
    "xbox-live": TO_MAIN_MENU + [
        ("menu", 1),                                                 # Xbox Live
        ("press", "c_gamertag_select_screen", "a-button", 2),        # the first item
        ("stay", 60),
    ],
    # the title's list of profiles and the main menu after it, then the run
    # ends (drives with several profiles, made one run at a time)
    "main-menu": TO_MAIN_MENU + [
        ("stay", 5),
    ],
    # the title's list of profiles alone, and whatever the game opens after
    # it for 60 s (a profile that remembers an account, with the
    # console's automatic sign-in on, goes to the sign-in at once)
    "title-profile": [
        ("press", "c_press_start_screen", "start-button", 3),
        ("profile",),
        ("stay", 60),
    ],
    # the sign-in and what the game makes of its end (with the
    # presence cache whole: the network problems dialog)
    "xbox-live-sign-in": TO_SIGN_IN + [
        ("stay", 90),
    ],
    # the sign-in, then the game's failure dialog ("network problems": the
    # troubleshooter or cancel) answered with its second item,
    # where the focus starts
    "xbox-live-sign-in-cancel": TO_SIGN_IN + [
        ("press", "c_dialog_choice_screen", "a-button", 2),          # cancel
        ("stay", 90),
    ],
    # the same, answered with its first item: the troubleshooter
    "xbox-live-sign-in-troubleshooter": TO_SIGN_IN + [
        ("move", "c_dialog_choice_screen", "dpad-up", 1),            # onto the first item
        ("press", "c_dialog_choice_screen", "a-button", 2),          # start the troubleshooter
        ("stay", 90),
    ],
    # a sign-in that ends connected (only with answers that no
    # service gives here), then A on the profile screen that
    # follows it ("press A to continue")
    "xbox-live-sign-in-continue": TO_SIGN_IN + [
        ("press", "c_4way_signin_screen", "a-button", 2),            # go on with the signed-in profile
        ("stay", 120),
    ],
}


# A system link game from the menus to its end: the host
# starts the game from the lobby, ends it from the pause screen after
# --game-seconds in the map, and takes the session back to the lobby from
# the results; a client joins and watches the same. Each plan is a head,
# a block made once for each game (--games) and a tail.
HOST_GAME = [
    ("after", "*", "=state 1", 10),                              # every client in the lobby (the pre-game state)
    ("move", "c_session_lobby_screen", "a-button", 2),           # the lobby's first item: start the game
    ("in-game", None),                                           # in the map for --game-seconds
    ("end-game",),                                               # START, the pause list's end game item, the dialog's first choice
    ("results", RESULTS_SECONDS),                                # the results, then B: the lobby again
]
CLIENT_GAME = [
    ("in-game", 0),                                              # in the map
    ("wait", RESULTS_SCREEN, SESSION_POST_GAME),                 # the results, when the host has ended the game
    ("wait", LOBBY_SCREEN, SESSION_PRE_GAME),                    # the lobby again, when the host has gone back
]
GAME_PLANS = {
    "system-link-host-game-end": (TO_SYSTEM_LINK + [
        ("press", "c_network_squad_browser_screen", "a-button", 2),   # the first item: create a game
        ("after", "*", "=joined", 30),                               # every client's join, then 30 s
    ], HOST_GAME, [("stay", 20)]),
    "system-link-join-game-end": (TO_SYSTEM_LINK + [
        ("after", "host", "c_session_lobby_screen", 20),
        ("join", "c_network_squad_browser_screen"),                  # the host's game
    ], CLIENT_GAME, [("stay", 20)]),
}
for _name, (_head, _block, _tail) in GAME_PLANS.items():
    PLANS[_name] = _head + _block + _tail


SQUAD_SCREEN = "c_squad_settings_screen"          # the lobby's settings: the map, the game type, the options
MAPS_SCREEN = "c_custom_game_maps_screen"         # the lobby's list of maps
TYPES_SCREEN = "c_variant_game_engine_type_screen"  # and of game types
VARIANTS_SCREEN = "c_custom_game_profile_screen"  # and of a type's variants
SIGN_IN_SCREEN = "c_4way_signin_screen"
EDIT_SCREEN = "c_profile_edit_menu_screen"        # a new profile's edit menu, which opens after its name
GUESTS_MARK = "=guests"
GUEST_WAIT = 60.0                                 # a guest's list or its player's coming, at most, after its press


def lobby_steps(map_moves, type_moves):
    """The leader's presses in the lobby for another map (MAP_MOVES items
    down its list) and another game type (TYPE_MOVES items down): none for
    a list with 0 moves. A map or a variant picked closes every screen back
    to the lobby, with the focus on its second item."""
    steps = []
    if map_moves:
        steps += [("press", LOBBY_SCREEN, "a-button", None), ("press", SQUAD_SCREEN, "a-button", None)] + \
            [("move", MAPS_SCREEN, "dpad-down", None)] * map_moves + [("press", MAPS_SCREEN, "a-button", None)]
    if type_moves:
        steps += [("press", LOBBY_SCREEN, "a-button", None), ("move", SQUAD_SCREEN, "dpad-down", None),
                  ("press", SQUAD_SCREEN, "a-button", None)] + \
            [("move", TYPES_SCREEN, "dpad-down", None)] * type_moves + \
            [("press", TYPES_SCREEN, "a-button", None), ("press", VARIANTS_SCREEN, "a-button", None)]
    if not steps:
        return []
    return [("move", LOBBY_SCREEN, "dpad-right", None)] + steps + [("move", LOBBY_SCREEN, "dpad-left", None)]


def with_guests(head, leads):
    """The guests come in once their copy is in a lobby, and a host waits for
    all of them."""
    lobby = max(i for i, step in enumerate(head) if step[0] in ("press", "join"))
    return head[:lobby + 1] + [("guests",)] + head[lobby + 1:] + ([("after", "*", GUESTS_MARK, 5)] if leads else [])


def fought(game):
    """A game's steps with the fight in place of the time in the map and of the
    end from the pause screen."""
    return [("fight",) if step[0] == "in-game" else step for step in game if step != ("end-game",)]


def games_without_the_host(name, args, quitter, stayers):
    """The steps of a copy that stays when the host quits: the session has
    another leader. With one copy left its game ends. With two or more it goes on,
    and the one that leads now ends it from its pause list. Each staying copy then
    taps B on the results, one after another."""
    later = QUIT_STAGGER * stayers.index(name)
    end = [("wait", RESULTS_SCREEN, SESSION_POST_GAME), ("results-any", RESULTS_SECONDS + later)]
    plan = [("in-game", 0), ("after", quitter, "=left", QUIT_AFTER + later), ("end-if-leader",)] + end
    # the games after it: started from the lobby by the copy that leads now, and ended by it, or fought to their end
    for _ in range(args.games - 1):
        plan += [("start-if-leader", LEADER_SECONDS)]
        plan += [("fight",), end[1]] if args.fight else \
            [("in-game", None), ("after", name, SESSION_MARK % SESSION_IN_GAME, args.game_seconds + later),
             ("end-if-leader",)] + end
    return plan


def game_plan(name, args, guests):
    """The plan of copy NAME, whose script is one of GAME_PLANS, with what the
    command line asks for. GUESTS: whether the run has any."""
    scripts = dict(spec.partition("=")[::2] for spec in args.copy)
    head, game, tail = GAME_PLANS[scripts[name]]
    leads = game is HOST_GAME
    review = [("review", 10)] if args.review else []
    if guests:
        head = with_guests(head, leads)
    if args.pause_look and not leads:
        game = game[:1] + [("pause-look", 15)] + game[1:]
    timed = game
    if args.fight:
        game = fought(game)
    if name in args.leave:
        return head + game[:-1] + [("leave-results", 5)] + tail
    if name in args.quit:
        return head + (HOST_GAME[:2] if leads else []) + [("in-game", QUIT_SECONDS), ("quit-game",)] + tail
    quitters = [n for n, script in scripts.items() if n in args.quit and script in GAME_PLANS and GAME_PLANS[script][1] is HOST_GAME]
    if quitters and not leads:
        stayers = [n for n, script in scripts.items() if n not in args.quit and n not in args.leave and script in GAME_PLANS]
        return head + games_without_the_host(name, args, quitters[0], stayers) + review + tail
    plan = list(head)
    for k in range(args.games):
        # which of the games are fought to their own end, and which the host ends
        steps = game if args.fight_games is None or k < args.fight_games else timed
        if leads:
            # another map and another kind of game, before the lobby's start item (the block's second step)
            moves = (args.next_map, args.next_type) if k else (args.map, args.type)
            steps = steps[:1] + lobby_steps(*moves) + steps[1:]
        plan += steps
    return plan + review + tail


def plan_of(name, script, args, guests, made_guests):
    """The steps of copy NAME: the plan SCRIPT names, changed by the command
    line. MADE_GUESTS: how many the copy signs in with new profiles."""
    plan = game_plan(name, args, guests) if script in GAME_PLANS else list(PLANS[script])
    if made_guests:
        plan.insert(plan.index(("press", SIGN_IN_SCREEN, "a-button", 2)), ("make-guests",))
    if args.last_stay is not None:
        plan[max(i for i, step in enumerate(plan) if step[0] == "stay")] = ("stay", args.last_stay)
    return plan
