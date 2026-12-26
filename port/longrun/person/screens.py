"""The numbers of the screens that the player goes through, as the game's source gives them (port/menus/README.md)."""

TITLE, PROFILES, KEYBOARD, MAIN = 0x9, 0xa, 0xa7, 0x6
SETTINGS, PROFILE_LIST, PROFILE_ACTIONS, EDIT, CONTROLLER = 0x13, 0xc1, 0xc2, 0x26, 0x27
LOOK_SPEED, LOOK_INVERT, VIBRATION = 0x2a, 0x2b, 0xb7
SIGN_IN, LOBBY, SQUAD, MAPS, TYPES, VARIANTS, STATISTICS = 0x1e, 0xe, 0x17, 0xce, 0xcf, 0xd0, 0x10
CAMPAIGN_MENU, LEVELS, DIFFICULTY, CAMPAIGN_WAIT = 0xda, 0xb, 0xc, 0xd1
PAUSE, SHARED_PAUSE, CHOICE, OK = 0x12, 0xc3, 7, 8
PAUSE_LAST = {PAUSE: 4, SHARED_PAUSE: 3}    # the row that leaves: the last one of each list
DIALOGS = (CHOICE, OK, 0xf0)
ASKS_FOR_PAD = 0x1b                         # the dialogs that ask for a gamepad: this and the gamepad's number, 1 to 4


def pad_asked_for(dialog):
    """The gamepad that a dialog asks a player to put back, or None."""
    pad = (dialog or 0) - ASKS_FOR_PAD
    return pad if 1 <= pad <= 4 else None
