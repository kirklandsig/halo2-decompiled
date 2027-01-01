"""The menus' screens in the running game's memory: which screen each window shows, and which row has the focus."""
from measures.results import RESULTS, results_page
from runner.memory import read_word

# WINDOWS lists the current screen pointers the runner reads in g_window_manager, topmost first.
# Labels give the channel and, where needed, the window index (window_manager_get_channel_window).
# Channel 5 has a separate window for each player's pause screen, dialogs and pages.
# See c_widget::widget_has_overlying_window for the order and tests/readings.py for the offset checks.
MANAGER = "g_window_manager"
WINDOWS = [("0", 0x40c), ("1.4", 0x3d4), ("1.0", 0x2f4), ("2", 0x618), ("3.4", 0x2bc), ("3.0", 0x1dc),
           ("4", 0x450), ("5.4", 0x19c), ("5.3", 0x15c), ("5.2", 0x11c), ("5.1", 0xdc), ("5.0", 0x9c),
           ("other", 0x34)]
SCREEN_ID = 0x70                                        # c_ui_screen::screen_id
# The group clock and step driver use these screen IDs to follow a game from sign-in through the results.
MAIN_MENU, TITLE_SCREEN, GAMES_LIST, SESSION_LOBBY, POSTGAME_RESULTS, SIGN_IN = 0x6, 0x9, 0xd, 0xe, 0x10, 0x1e
# A dialog's own number (c_dialog_screen::dialog_id), the windows it can open in (a controller's reconnect dialog opens
# in channel 0: controller_reconnect_dialog_update) and the screens that are dialogs
DIALOG_ID = 0x610
DIALOG_WINDOWS = [window for window in WINDOWS if window[0] in ("0", "1.4", "3.4", "5.3", "5.2", "5.1", "5.0")]
DIALOG_SCREENS = (7, 8, 0xf0)
# Several variant pages share a screen ID. Read the category or setting to distinguish them.
# variant_category_screen_open and variant_setting_screen_open write these fields in profile_and_variant_screens.cpp.
SCREEN_DETAILS = {0xdd: (0xc9c, "category"), 0xde: (0xc9c, "category"), 0xdf: (0x9b4, "setting")}
# The campaign screens that stop a guarded run. Choosing Campaign on the main menu opens the options dialog
# (0xda) unless the game requires online play.
GUARD_SCREENS = {0xda: "campaign options", 0xd1: "campaign loading", 0xb: "level select", 0xc: "difficulty"}

# Follow the focused widget's parents to find its list item or button (c_ui_widget::has_focus_in_subtree).
# Scrolling changes which record each visible item shows. Find the item's datum_index among the pool's
# used records to get its row in the full list. For buttons, count siblings of the same type.
WINDOW_FOCUS = 0x2c                                     # past the window's screen
NO_SCREEN_IN_FRONT = (None, None, None, None)                   # window, screen ID, row, row count (read_focus)
WIDGET_TYPE, WIDGET_PARENT, WIDGET_CHILD, WIDGET_NEXT = 0x4, 0x10, 0x14, 0x18
WIDGET_ITEM, WIDGET_BUTTON = 2, 3                       # the types of a list's item and of a button
WIDGET_DEPTH, WIDGETS_MAX = 16, 256                     # how deep and how long a chain of widgets is followed
LIST_DATA, ITEM_DATUM = 0x70, 0x70                      # c_ui_item_list::data, c_ui_list_entry::datum_index
NO_DATUM = 0xffffffff                                  # unsigned -1, no record assigned to this item
# a record pool: its room, a record's size, one past the highest occupied index, its records, and a bit for each in use
POOL_MAXIMUM, POOL_SIZE, POOL_HIGH_WATER, POOL_DATA, POOL_BITMAP = 0x20, 0x24, 0x38, 0x44, 0x48
# (the longest list a menu makes, the variants', has room for 0x1066 rows)
POOL_ROWS_MAX = 0x2000


def describe(screens, dialogs, names):
    """A watch row in words: each window's screen from the top down."""
    parts = []
    for window, _ in WINDOWS:
        if window in screens:
            sid = screens[window]
            text = "%s %s (0x%x)" % (window, names.get(sid, "screen"), sid)
            if window in dialogs:
                text += " %s 0x%x" % (SCREEN_DETAILS[sid][1] if sid in SCREEN_DETAILS else "dialog",
                                      dialogs[window])
            parts.append(text)
    return "; ".join(parts) or "no screen"


def top_screen(screens):
    for window, _ in WINDOWS:
        if window in screens:
            return screens[window]
    return None


def state_at(rows, second):
    """Return the last row at or before SECOND, or None before the first. Rows start with the time in run order."""
    found = None
    for row in rows:
        if row[0] <= second:
            found = row
        else:
            break
    return found


def focus_on_screen(reading, screen):
    """Return [row, row count] if the focus reading belongs to this screen, else None.
    READING is [second, window, screen ID, row, row count]: a time and what read_focus gave."""
    if not reading or screen is None or reading[2] != screen:
        return None
    return list(reading[3:5])


def row_words(row, rows):
    """A focus reading (or an expected one) in words."""
    def word(v):
        return "?" if v is None else str(v)
    return "no row" if row == 0 and rows is None else "row %s of %s" % (word(row), word(rows))


def screens_in_order(watch, names):
    """The run's screens in the order they came: each change of the windows' screens, with its second."""
    out, prev = [], None
    for seconds, screens, dialogs in watch:
        text = describe(screens, dialogs, names)
        if text != prev:
            out.append({"second": seconds, "screens": text, "top": top_screen(screens)})
            prev = text
    return out


def read_screens(mem, base):
    """Return two dictionaries keyed by window, one for screen IDs and one for dialog IDs or variant details.
    An unreadable window pointer invalidates the reading. Skip individual IDs or details that cannot be read."""
    screens, dialogs = {}, {}
    for window, off in WINDOWS:
        ptr = read_word(mem, base + off)
        if ptr is None:
            return None
        if ptr:
            sid = read_word(mem, ptr + SCREEN_ID)
            if sid is not None:
                screens[window] = sid
                if (window, off) in DIALOG_WINDOWS and sid in DIALOG_SCREENS:
                    did = read_word(mem, ptr + DIALOG_ID)
                    if did is not None:
                        dialogs[window] = did
                elif sid in SCREEN_DETAILS:
                    detail = read_word(mem, ptr + SCREEN_DETAILS[sid][0])
                    if detail is not None:
                        dialogs[window] = detail
    return screens, dialogs


def read_page(mem, base):
    """Return the page number, 1 to 6, if the first screen found from the top is a results screen.
    Skip empty windows and unreadable window pointers. Return None if no such page can be read."""
    for _, off in WINDOWS:
        screen = read_word(mem, base + off)
        if screen:
            return results_page(mem, screen) if read_word(mem, screen + SCREEN_ID) in RESULTS else None
    return None


def read_pool_row(mem, pool, datum):
    """The row DATUM is in a record pool and the pool's rows: (row counted from 1 or 0 for no datum, rows), or None when
    a memory read or pool check fails, including when the pool does not hold the datum."""
    maximum = read_word(mem, pool + POOL_MAXIMUM)
    high = read_word(mem, pool + POOL_HIGH_WATER)
    bitmap = read_word(mem, pool + POOL_BITMAP)
    if maximum is None or high is None or not bitmap or not 0 <= high <= maximum <= POOL_ROWS_MAX:
        return None
    used = 0
    for i in range((high + 31) // 32):
        word = read_word(mem, bitmap + 4 * i)
        if word is None:
            return None
        used |= word << (32 * i)
    used &= (1 << high) - 1
    rows = bin(used).count("1")
    if datum == NO_DATUM:
        return 0, rows

    # The low half selects the record. Check the high half to catch a slot reused for another datum.
    index = datum & 0xffff
    size = read_word(mem, pool + POOL_SIZE)
    data = read_word(mem, pool + POOL_DATA)
    if not size or not data or not used >> index & 1 or read_word(mem, data + size * index, 2) != datum >> 16:
        return None
    return bin(used & ((1 << index) - 1)).count("1") + 1, rows


def read_focus(mem, base):
    """Reads which row has focus on the top screen. Returns [window, screen ID, row, row count], or None if the
    reading fails its checks. Rows start at 1. Row 0 means no focused row was found. The count is None when
    no list or button group is found."""
    for window, off in WINDOWS:
        screen = read_word(mem, base + off)
        if screen is None:
            return None
        if screen:
            break
    else:
        return None
    sid = read_word(mem, screen + SCREEN_ID)
    widget = read_word(mem, base + off + WINDOW_FOCUS)
    chain = []
    while widget and widget != screen and len(chain) < WIDGET_DEPTH:
        chain.append((widget, read_word(mem, widget + WIDGET_TYPE)))
        widget = read_word(mem, widget + WIDGET_PARENT)
    if sid is None or (chain and widget != screen):
        return None
    for i, (widget, kind) in enumerate(chain):
        parent = chain[i + 1][0] if i + 1 < len(chain) else screen
        if kind == WIDGET_ITEM:
            pool = read_word(mem, parent + LIST_DATA) if parent != screen else None
            datum = read_word(mem, widget + ITEM_DATUM)
            if pool is None or datum is None:
                return None
            if pool:
                got = read_pool_row(mem, pool, datum)
                return None if got is None else [window, sid, got[0], got[1]]
        if kind in (WIDGET_ITEM, WIDGET_BUTTON):
            row = rows = 0
            other = read_word(mem, parent + WIDGET_CHILD)
            for _ in range(WIDGETS_MAX):
                if not other:
                    break
                if read_word(mem, other + WIDGET_TYPE) == kind:
                    rows += 1
                    if other == widget:
                        row = rows
                other = read_word(mem, other + WIDGET_NEXT)
            return [window, sid, row, rows] if row else None
    return [window, sid, 0, None]
