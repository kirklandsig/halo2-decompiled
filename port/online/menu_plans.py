"""Define the steps each copy's gamepad takes through the menus and games.

Start at plan_of to see how a script name and command-line options select
the steps. PLANS holds the named plans. game_plan builds the plans that
can span several games. The step reference below describes what
menu_planner.py does with each step."""
from menu_screens import (DIALOG_SCREEN, LOBBY_SCREEN, PROFILE_ACCOUNTS, RESULTS_SCREEN, SESSION_IN_GAME,
                          SESSION_MARK, SESSION_POST_GAME, SESSION_PRE_GAME)

# A plan: the steps a copy's gamepad takes through the menus, each made when
# the copy shows what the step waits for (menu_pad.c presses the buttons).
# A MARK is a name in a copy's history that begins with "=", kept with the
# time it was set: "=joined", "=left", "=guests", "=leads" or "=state N".
# "=leads" means the copy leads the session. N is the
# session's owner state, read from the copy's memory: 1 in the lobby before
# a game, 3 in the game, 4 at the results (SESSION_NAMES in menu_screens.py).
#   ("press", SCREEN, BUTTON, HOLD): when SCREEN is shown and the screens have
#       not changed for SETTLE seconds, press. Then wait for the screens to
#       change and settle for SETTLE seconds. If the original screens remain,
#       press again after CHANGE_WAIT seconds (at most PRESSES
#       presses: the profile screen takes no button for up to 90 s while
#       three copies start together)
#   ("move", SCREEN, BUTTON, HOLD): press once, then wait MOVE_WAIT seconds
#       without waiting for the screens to change.
#   HOLD is in seconds. None means a tap (menu_pad.c), normally one gamepad
#       read for a digital button and two for an analog button. A held dpad
#       direction repeats after 250 ms, so use taps for single moves.
#   ("after", COPY, SCREEN, SECONDS): wait until copy COPY has shown SCREEN
#       for SECONDS ("=joined": since COPY's "join" step found it joined)
#   ("menu", ITEM): choose the main menu's item ITEM (0 campaign, 1 Xbox
#       Live, 2 split screen, 3 system link, 4 settings): once the main menu
#       has been shown for MENU_SETTLE seconds, a dpad-down (or up) tap for
#       each item from the item in focus, then A. The screen that follows says which item was chosen
#       (MENU_RESULTS); when it is another one (a move the menu did not take
#       yet), B goes back and the choice is made again from there. A plan
#       has MENU_CHOICE_RETRIES such retries in all, with those of "expect".
#   ("expect", SCREEN, ITEM): the screens the last press led to must have
#       SCREEN; when they do not (the main menu's split screen item leads to
#       the same sign-in screen as system link, and then to a lobby without
#       the browser), B goes back until the main menu is visible without
#       the sign-in screen or lobby. Repeat the choice from item ITEM.
#   ("join", SCREEN): choose the game below "Create New Game" in the
#       system link browser. Tap dpad-down and A on consecutive reads.
#       A change in the number of games rebuilds the list and tries to keep
#       the focus (network_squad_browser_rebuild_items). A game can disappear after
#       2 s without a reply (system_link_search_update).
#       A key made in the trace means this copy created its own game.
#       Press B and retry unless the attempt count has reached JOIN_TRIES.
#       A message on the main menu means the join failed. Press A and
#       repeat the plan from the main menu. Stop at the failure limit
#       (--join-failures, default JOIN_FAILURES), leaving the message up.
#   ("stay", SECONDS): wait
#   ("after", "*", MARK, SECONDS): wait until every joining copy still
#       present has had MARK in its history for SECONDS. Ignore copies
#       marked "=left". At least one joining copy must remain.
#   ("in-game", SECONDS): wait for SECONDS in owner state 3 with no screen
#       shown. None uses --game-seconds. Once the step sees play begin,
#       results in owner state 4 end the wait early and skip an immediately
#       following "end-game" step.
#   ("end-game",): the leader ends the game for everyone. Tap START,
#       choose End Game and confirm the first choice in dialog 0xaf
#       (session_party_request_game_end). Planner.end_game_step checks
#       the focus in memory after each move (PauseList, ChoiceDialog).
#       Stop if the list cannot be read. Its first item quits the game.
#   ("quit-game",): --quit COPY chooses Quit from the same list and
#       confirms the first choice in one of DIALOG_QUIT
#       (mp_pause_game_quit_confirmed). Mark the copy "=left" when it
#       leaves the in-game state and shows a screen without the pause
#       menu, or when the wait reaches twice CHANGE_WAIT.
#   ("results", SECONDS): the post-game statistics screen
#       (c_postgame_statistics_screen) shown for SECONDS, then a tap of B:
#       for the session's leader that is the way back to the lobby
#       (handle_back: session_party_return_to_lobby); the step ends with the lobby shown
#       and the session's owner state 1
#   ("end-if-leader",): after the host quits, each remaining copy checks
#       its pause list. The new leader has End Game and chooses it.
#       The others close the list with B. Skip this step if the game
#       has already ended.
#   ("results-any", SECONDS): after SECONDS on the results, press B.
#       The leader returns everyone to the lobby. If another copy gets
#       the leave dialog (0x98), it presses B to stay and waits for the
#       leader. The step also ends if the lobby returns before the press.
#   ("fight",): once in the map, the copy's player walks to the others and
#       fights them (menu_fight.py's Fighter) until the game ends by its own
#       rules. With --fight-copy, only the named copies' Fighters fire
#       and strike. Guests can still do both on any copy.
#       The step ends with the results shown and the session's owner
#       state 4 (--fight, Planner.fight_step)
#   ("start-if-leader", SECONDS): start the next game on the leader.
#       After the host quits, each remaining copy checks its memory to
#       see whether it leads. Once the lobby is back and the session is
#       in the pre-game state, the leader waits SECONDS and taps A on
#       the first lobby item. The others wait. Each copy finishes the
#       step when its session enters the next game (Planner.start_if_leader_step).
#   ("wait", SCREEN, STATE): until the copy shows SCREEN with its session's
#       owner state STATE (a client's view of the game's end)
#   ("pause-look", SECONDS): after SECONDS more in the game, a tap of
#       START, the pause list read from the copy's memory and noted, then
#       a tap of B, which closes the pause screen
#       (c_mp_pause_game_list_item::on_event); nothing is chosen (--pause-look:
#       what a joining copy's pause list holds)
#   ("leave-results", SECONDS): a joining copy leaves from the results
#       (--leave COPY): the results shown for SECONDS, a tap of
#       B, which for a machine that does not lead asks with choice dialog
#       0x98; the dialog read from the copy's memory, the focus moved onto
#       its first choice, A. The step ends when the copy's session has
#       left the post-game state and both the results and the dialog are gone. The copy's
#       history gets the mark "=left", and a host's wait for every client
#       ("after" with "*") no longer counts it.
#   ("review", SECONDS): in the lobby after a game, the white button: the
#       last game's results again (c_session_lobby_screen::on_event, button 5:
#       postgame_lobby_show_last_game_results, while the results have players), the screen read
#       to be that review (ResultsScreen), shown for SECONDS, then B, which
#       there only closes it; the step ends with the lobby alone again
#       (--review)
#   ("make-guests",): try to create a profile for each of the --make-guests
#       extra gamepads in turn (Planner.guests_step). Press A on the sign-in
#       screen. Move up to "create new profile" if both its position and the
#       focus are known. Otherwise take the item in focus. Close an empty
#       list with B and skip that guest. For a new profile, press START on
#       the name screen and B on the edit menu.
#   ("guests",): in the lobby, each guest presses START and takes the
#       profile in focus. Wait for Session.read_session_details to show that player
#       before starting the next guest. If no profile is available,
#       close the list with B and skip that guest. Mark the copy
#       "=guests" when every guest has had a turn. The host waits for this mark.
#   lobby_steps(MAP, TYPE) builds "press" and "move" steps for the leader.
#       MAP and TYPE count moves down each list. Zero leaves that setting
#       alone. For a new game type, choose the variant in focus.
#   ("accounts", WANT, BUTTON, HOLD): choose "Don't sign in" for None
#       or account number WANT among those shown, counting from 1.
#       Planner.accounts_step checks each move in AccountList and presses A
#       on the chosen item. BUTTON and HOLD are for retries.
#   ("profile",): choose a profile at the title screen. The focus starts
#       on the gamepad's last profile or the first item.
#       Planner.profile_target prefers --profile-name. Otherwise --profile
#       selects a new profile, a saved one on the drive (kept), or the
#       item in focus (any). The cached "Default" does not count as kept.
#       Check each move in ProfileList. If the list cannot be read,
#       stop for --profile-name, otherwise press A on the item in focus.
#       For a new profile, START accepts the suggested name. Stop if
#       --profile new selects a saved profile instead.
#       If --profile kept opens the name screen, retry once if the drive
#       starts with a named save folder. These folders can also hold game
#       variants, so the count does not guarantee a saved profile.
#       B cancels the name. If the list does not return, START reopens it
#       from the title. Down then A tries the first item below
#       "create new profile". Stop at the name
#       screen if there is no named save or the retry reaches it again.
SETTLE = 8.0
CHANGE_WAIT = 30.0
PRESSES = 8
PRESS_HOLD_SECONDS = 2
MOVE_WAIT = 6.0
MENU_CHOICE_RETRIES = 3
MENU_SETTLE = 20.0
MENU_MOVE_WAIT = 6.0              # seconds after each dpad tap in the main menu
JOIN_TRIES = 5
JOIN_FAILURES = 5                 # --join-failures, unless it says otherwise
END_RETRIES = 3                   # retries across the pause list and confirmation dialog
END_WAIT = 12.0                   # the end-game step: seconds before START is tapped again
END_SETTLE = 3.0                  # and the seconds a pause screen or dialog is shown before its list is read
GAME_SECONDS = 60                 # default seconds in the map for --game-seconds
RESULTS_SECONDS = 20              # seconds on the results before B
QUIT_SECONDS = 20                 # seconds in the map before --quit opens the pause menu
QUIT_AFTER = 25                   # seconds after the host leaves before the first remaining copy pauses
LEADER_SECONDS = 15               # seconds back in the lobby before the leader starts the next game
QUIT_STAGGER = 8                  # seconds between copies opening the pause menu and between their presses of B
SCREEN_OF_THE_MAIN_MENU = "c_main_menu_screen"
OK_DIALOG = "c_dialog_ok_screen"
PROFILE_NAME = "c_virtual_keyboard_screen"
PROFILE_DIALOGS = (DIALOG_SCREEN, OK_DIALOG)
PROFILE_TASK = "c_online_task_screen"    # the sign-in's wait (online_task_screen_open), after A on a profile that remembers an account
PROFILE_TITLE = "c_press_start_screen"
# the profile step's button when nothing changed after a press, by its phase
PROFILE_AGAIN = {"chosen": "a-button", "named": "start-button", "cancel": "b-button", "title": "start-button",
                 "signin-cancel": "a-button", "retitle": "start-button"}
SPLIT_SCREEN, SYSTEM_LINK = 2, 3  # both open the same sign-in screen
SIGN_IN_SCREEN = "c_4way_signin_screen"
BROWSER_SCREEN = "c_network_squad_browser_screen"
MENU_RESULTS = (("c_campaign_options_dialog", 0), (PROFILE_ACCOUNTS, 1), (SIGN_IN_SCREEN, None),
                ("c_settings_screen", 4))
SIGN_IN_STEP = ("press", SIGN_IN_SCREEN, "a-button", PRESS_HOLD_SECONDS)
TO_PROFILE = [
    ("press", PROFILE_TITLE, "start-button", 3),
    ("profile",),                                                # the list of profiles: a saved one, or a new one and its name
]
TO_MAIN_MENU = TO_PROFILE + [
    ("accounts", None, "a-button", PRESS_HOLD_SECONDS),          # the list of accounts: "Don't sign in"
]
TO_SYSTEM_LINK = TO_MAIN_MENU + [
    ("menu", SYSTEM_LINK),
    SIGN_IN_STEP,
    ("expect", BROWSER_SCREEN, SPLIT_SCREEN),
]
TO_HOST_LOBBY = TO_SYSTEM_LINK + [
    ("press", BROWSER_SCREEN, "a-button", PRESS_HOLD_SECONDS),   # the first item creates a game
]
# Some plans wait for another copy by its name (--copy NAME=SCRIPT). The
# joining plans need a copy named "host". "system-link-host" and
# "system-link-host-start" need one named "client".
TO_JOINED_LOBBY = TO_SYSTEM_LINK + [
    ("after", "host", LOBBY_SCREEN, 20),
    ("join", BROWSER_SCREEN),
]
# the Xbox Live item with the first of the port's accounts (PORT_ONLINE_ACCOUNTS, listed after "Don't Sign In"): the sign-in task
TO_SIGN_IN = TO_MAIN_MENU + [
    ("menu", 1),                                                 # Xbox Live
    ("accounts", 1, "a-button", PRESS_HOLD_SECONDS),             # the list of accounts: the first account
]
PLANS = {
    "system-link-host": TO_HOST_LOBBY + [
        ("after", "client", "=joined", 120),                         # the client's join, then 120 s
        ("stay", 0),
    ],
    "system-link-host-start": TO_HOST_LOBBY + [
        ("after", "client", "=joined", 30),                          # the client's join, then 30 s
        ("move", LOBBY_SCREEN, "a-button", PRESS_HOLD_SECONDS),      # the lobby's first item: start the game
        ("stay", 600),                                               # (the lobby stays while the map loads)
    ],
    "system-link-join": TO_JOINED_LOBBY + [
        ("stay", 120),
    ],
    "xbox-live": TO_MAIN_MENU + [
        ("menu", 1),                                                 # Xbox Live
        ("press", PROFILE_ACCOUNTS, "a-button", PRESS_HOLD_SECONDS), # the first item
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
    "title-profile": TO_PROFILE + [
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
        ("press", DIALOG_SCREEN, "a-button", PRESS_HOLD_SECONDS),    # cancel
        ("stay", 90),
    ],
    # the same, answered with its first item: the troubleshooter
    "xbox-live-sign-in-troubleshooter": TO_SIGN_IN + [
        ("move", DIALOG_SCREEN, "dpad-up", 1),                       # onto the first item
        ("press", DIALOG_SCREEN, "a-button", PRESS_HOLD_SECONDS),    # start the troubleshooter
        ("stay", 90),
    ],
    # a sign-in that ends connected (only with answers that no
    # service gives here), then A on the profile screen that
    # follows it ("press A to continue")
    "xbox-live-sign-in-continue": TO_SIGN_IN + [
        SIGN_IN_STEP,                                                # go on with the signed-in profile
        ("stay", 120),
    ],
}


# A system link game from the menus to its end: the host
# starts the game from the lobby, ends it from the pause screen after
# --game-seconds in the map, and takes the session back to the lobby from
# the results; a client joins and watches the same. Each plan is a head,
# a block made once for each game (--games) and a tail.
HOST_GAME = [
    ("after", "*", SESSION_MARK % SESSION_PRE_GAME, 10),         # every client in the lobby
    ("move", LOBBY_SCREEN, "a-button", PRESS_HOLD_SECONDS),      # the lobby's first item: start the game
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
    "system-link-host-game-end": (TO_HOST_LOBBY + [
        ("after", "*", "=joined", 30),                               # every client's join, then 30 s
    ], HOST_GAME, [("stay", 20)]),
    "system-link-join-game-end": (TO_JOINED_LOBBY, CLIENT_GAME, [("stay", 20)]),
}
for _name, (_head, _block, _tail) in GAME_PLANS.items():
    PLANS[_name] = _head + _block + _tail


SQUAD_SCREEN = "c_squad_settings_screen"          # the lobby's settings: the map, the game type, the options
MAPS_SCREEN = "c_custom_game_maps_screen"         # the lobby's list of maps
TYPES_SCREEN = "c_variant_game_engine_type_screen"  # and of game types
VARIANTS_SCREEN = "c_custom_game_profile_screen"  # and of a type's variants
EDIT_SCREEN = "c_profile_edit_menu_screen"        # a new profile's edit menu, which opens after its name
GUESTS_MARK = "=guests"
GUEST_WAIT = 60.0                                 # seconds from the last request for the list or from A for the player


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
    gets a turn to tap B on the results unless the lobby returns first."""
    later = QUIT_STAGGER * stayers.index(name)
    results = ("results-any", RESULTS_SECONDS + later)
    end = [("wait", RESULTS_SCREEN, SESSION_POST_GAME), results]
    plan = [("in-game", 0), ("after", quitter, "=left", QUIT_AFTER + later), ("end-if-leader",)] + end
    # the games after it: started from the lobby by the copy that leads now, and ended by it, or fought to their end
    for _ in range(args.games - 1):
        plan += [("start-if-leader", LEADER_SECONDS)]
        plan += [("fight",), results] if args.fight else \
            [("in-game", None), ("after", name, SESSION_MARK % SESSION_IN_GAME, args.game_seconds + later),
             ("end-if-leader",)] + end
    return plan


def game_plan(name, scripts, args, guests):
    """The plan of copy NAME, whose script is one of GAME_PLANS, with what the
    command line asks for. GUESTS: whether the run has any."""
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
        # its first game up to the results, without the last wait for the lobby
        return head + game[:-1] + [("leave-results", 5)] + tail
    if name in args.quit:
        # a host first waits for the clients and starts the game (HOST_GAME's first two steps)
        return head + (HOST_GAME[:2] if leads else []) + [("in-game", QUIT_SECONDS), ("quit-game",)] + tail
    quitters = [n for n, script in scripts.items()
                if n in args.quit and script in GAME_PLANS and GAME_PLANS[script][1] is HOST_GAME]
    if quitters and not leads:
        stayers = [n for n, script in scripts.items()
                   if n not in args.quit and n not in args.leave and script in GAME_PLANS]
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


def plan_of(name, scripts, args, guests, made_guests):
    """Return the steps for copy NAME using its entry in SCRIPTS and the command-line options.
    MADE_GUESTS counts the extra gamepads that try to create profiles
    on the sign-in screen. GUESTS determines whether game plans include
    guest sign-in in the lobby."""
    script = scripts[name]
    plan = game_plan(name, scripts, args, guests) if script in GAME_PLANS else list(PLANS[script])
    if made_guests:
        plan.insert(plan.index(SIGN_IN_STEP), ("make-guests",))
    if args.last_stay is not None:
        plan[max(i for i, step in enumerate(plan) if step[0] == "stay")] = ("stay", args.last_stay)
    return plan
