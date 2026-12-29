"""The cases of trouble.py by name, and the places in the game where its window is closed."""

# (a place's name is a folder's too, and Windows's command interpreter takes a comma in one for the end of a word)
CLOSES = {"closes-menus": ("name", "title", "players", "main", "settings", "controller", "saving",
                           "sign-in", "lobby", "maps"),
          "closes-campaign": ("campaign menu", "difficulty", "loading", "scene", "level", "scene in the level", "pause",
                              "question"),
          "closes-own-scene": ("own scene", "past own scene"),
          "closes-together": ("level", "campaign of two", "level again"),
          "closes-shared": ("shared loading", "shared game", "shared pause", "statistics")}
# who begins in the two starts of "gamepads"
GAMEPADS = ("gamepad first", "keyboard first")
# where the user signs out of Windows, one start after another, and the start that finds what they left
SIGN_OUTS = ("main menu", "in the level", "the next start")
PLACES = {**CLOSES, "gamepads": GAMEPADS, "signed-out": SIGN_OUTS}
CASES = tuple(PLACES) + ("sleep-stop", "sleep-night", "card", "folder-closed", "folder-marked",
                         "folder-no-new", "folder-full", "killed-saving")

# For each killed-saving run, milliseconds from the new file's appearance to termination. None means a normal exit.
KILLS = (None, 0, 5, 40, None)

# At these places, closing the window must leave the single-player campaign level before exiting.
LEVEL = ("scene", "level", "scene in the level", "pause", "question", "own scene", "past own scene", "level again")
