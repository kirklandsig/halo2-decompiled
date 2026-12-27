"""Screen and dialog IDs used by the scripted player to navigate the game."""

TITLE, PROFILES, KEYBOARD, MAIN = 0x9, 0xa, 0xa7, 0x6
SETTINGS, PROFILE_LIST, PROFILE_ACTIONS, EDIT, CONTROLLER = 0x13, 0xc1, 0xc2, 0x26, 0x27
LOOK_SPEED, LOOK_INVERT, VIBRATION = 0x2a, 0x2b, 0xb7
ACCOUNT = 0x14                              # with a network, before the main menu: an online account, whose first row is none
SIGN_IN, LOBBY, SQUAD, MAPS, TYPES, VARIANTS, STATISTICS = 0x1e, 0xe, 0x17, 0xce, 0xcf, 0xd0, 0x10
CAMPAIGN_OPTIONS, LEVELS, DIFFICULTY, CAMPAIGN_LOADING = 0xda, 0xb, 0xc, 0xd1
PAUSE, SHARED_PAUSE = 0x12, 0xc3
CHOICE, OK, OTHER_CHOICE = 7, 8, 0xf0
PAUSE_LEAVE_ROW = {PAUSE: 4, SHARED_PAUSE: 3}  # the rows used to leave, assuming no change of teams in split screen
DIALOGS = (CHOICE, OK, OTHER_CHOICE)
PAD_DIALOG_BASE = 0x1b                      # Add the gamepad number (1 to 4) to get its reconnect dialog ID.


def pad_asked_for(dialog):
    """The gamepad that a dialog asks a player to put back, or None."""
    pad = (dialog or 0) - PAD_DIALOG_BASE
    return pad if 1 <= pad <= 4 else None
