"""The cases of trouble.py by name, and the places in the game where its window is closed."""

# (a place's name is a folder's too, and Windows's command interpreter takes a comma in one for the end of a word)
CLOSES = {"closes-menus": ("name", "title", "players", "main", "settings", "controller", "saving", "sign-in", "lobby", "maps"),
          "closes-campaign": ("campaign menu", "difficulty", "loading", "scene", "level", "scene in the level", "pause",
                              "question"),
          "closes-own-scene": ("own scene", "past own scene"),
          "closes-together": ("level", "campaign of two", "level again"),
          "closes-shared": ("shared loading", "shared game", "shared pause", "statistics")}
CASES = tuple(CLOSES) + ("sleep-stop", "sleep-night", "card", "folder-closed", "folder-no-new", "folder-full", "killed-saving")
# the starts of killed-saving: the milliseconds from the moment the save's new file is there to the program's end (None: left as usual)
KILLS = (None, 0, 5, 40, None)
# the places in a level, which a close leaves first
LEVEL = ("scene", "level", "scene in the level", "pause", "question", "own scene", "past own scene", "level again")
