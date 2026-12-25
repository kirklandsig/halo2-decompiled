"""port/online/menu_screens.py: what menu_run.py reads from a copy's memory: the
names of an image's addresses, the screens the game shows, the lists on them
with the item in focus, the session, and the results.

Nothing here changes a copy. Each reader is made for one image, since a Linux
and a Windows program have their own addresses; every one takes a menu_copies.Copy
and gives None when the copy's memory does not hold a whole answer."""
import os
import re
import struct
import subprocess

MAP_ROW_RE = re.compile(r"^\s*([0-9a-f]{4}):([0-9a-f]{8})\s+(\S+)\s+([0-9a-f]{8,16})\s+\S")
MAP_SECTION_RE = re.compile(r"^\s*([0-9a-f]{4}):([0-9a-f]{8})\s+([0-9a-f]+)H\s+(\S+)\s+(CODE|DATA)\s*$")
MAP_BASE_RE = re.compile(r"^\s*Preferred load address is ([0-9a-fA-F]+)")


def map_symbols(map_file):
    """(the rows, the preferred load address) of a Windows image's map file
    (the linker's /MAP): each public and static symbol as (address, kind,
    name), in the address's order, with the address the image has at its
    preferred base, the kind in nm's letters by the row's section (T in a
    code section, D in .data or .bss, R in any other), and the name as the
    ELF image has it: a C name without the underscore a 32-bit COFF object
    puts in front (C++ names, which start with '?', and fast-call names,
    with '@', are left)."""
    sections = {}                 # number -> [(start, end, letter)]
    rows = []
    base = 0
    with open(map_file, errors="replace") as f:
        for line in f:
            m = MAP_SECTION_RE.match(line)
            if m:
                start = int(m.group(2), 16)
                name = m.group(4)
                letter = "T" if m.group(5) == "CODE" else "D" if name.split("$")[0] in (".data", ".bss") else "R"
                sections.setdefault(m.group(1), []).append((start, start + int(m.group(3), 16), letter))
                continue
            m = MAP_BASE_RE.match(line)
            if m:
                base = int(m.group(1), 16)
                continue
            m = MAP_ROW_RE.match(line)
            if not m or m.group(1) == "0000":
                continue
            offset = int(m.group(2), 16)
            letter = next((k for a, b, k in sections.get(m.group(1), ()) if a <= offset < b), "R")
            name = m.group(3)
            if name.startswith("_") and not name.startswith("__imp_"):
                name = name[1:]
            rows.append((int(m.group(4), 16), letter, name))
    rows.sort(key=lambda r: r[0])
    return rows, base


def image_symbols(image):
    """(the image's defined symbols as (address, kind, name) in the
    address's order, its preferred load address): an ELF image's own (nm;
    the address 0, as it is not moved), or a Windows image's from the map
    file beside it (map_symbols)."""
    if image.endswith(".exe"):
        return map_symbols(os.path.splitext(image)[0] + ".map")
    out = subprocess.run(["nm", "-n", "--defined-only", image], capture_output=True, text=True).stdout
    rows = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3:
            rows.append((int(parts[0], 16), parts[1], parts[2]))
    return rows, 0


def mapped_base(pid, image):
    """Where the image's file is mapped from its first byte in the process
    (/proc/PID/maps), or None while it is not: a Windows copy's image in
    its Wine process, which Wine starts in the process the runner started."""
    real = os.path.realpath(image)
    try:
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                parts = line.split(None, 5)
                if len(parts) == 6 and int(parts[2], 16) == 0 and parts[5].rstrip("\n") == real:
                    return int(parts[0].split("-")[0], 16)
    except (OSError, ValueError):
        pass
    return None


class Names:
    """The image's code symbols, to name a code address: the function it is
    in, with Microsoft's decoration taken off where it is plain."""

    def __init__(self, image):
        self.syms = [(a, n) for a, k, n in image_symbols(image)[0] if k in "tTwW"]
        self.addrs = [a for a, _ in self.syms]
        # a Windows image's linker folds functions with the same code into
        # one, which then has every one of their names: such a place is
        # named by the first of them in the alphabet, and says how many
        self.folded = {}
        if image.endswith(".exe"):
            for a, n in self.syms:
                self.folded.setdefault(a, set()).add(self.plain(n))
            self.folded = dict((a, sorted(v)) for a, v in self.folded.items() if len(v) > 1)

    @staticmethod
    def plain(name):
        # ?member@class@@... or ?function@@..., with '@' as it is or as the
        # character link.py's renamed link puts in its place ('~')
        m = re.match(r"\?([A-Za-z_]\w*)[@~](?:([A-Za-z_]\w*)[@~])?[@~]", name)
        if m:
            return m.group(2) + "::" + m.group(1) if m.group(2) else m.group(1)
        m = re.match(r"^_?([A-Za-z_]\w*?)(?:[@~]\d+)?$", name)
        return m.group(1) if m else name

    def where(self, address):
        import bisect
        i = bisect.bisect_right(self.addrs, address) - 1
        if i < 0:
            return "0x%08x" % address
        base, name = self.syms[i]
        if address - base > 0x100000:
            return "0x%08x" % address
        if base in self.folded:
            return "%s+0x%x (one code for %d functions)" % (self.folded[base][0], address - base,
                                                           len(self.folded[base]))
        return "%s+0x%x" % (self.plain(name), address - base)


# ---------------------------------------------------------------- screens

WINDOW_MANAGER = "g_window_manager"         # the game's window manager (include/window_channels.h)
VTABLE_RE = re.compile(r"^\?\?_7([A-Za-z_]\w*)[@~][@~]6B[@~]$")


class Screens:
    """The screens a copy shows, read from its memory as link.py's sampler
    reads a run's (the parent may read /proc/PID/mem): every screen object
    the window manager points at, named by its class's table of virtual
    functions in the image's symbols."""

    def __init__(self, image):
        self.tables = {}
        self.manager = None
        syms = []
        for address, kind, name in image_symbols(image)[0]:
            syms.append(address)
            m = VTABLE_RE.match(name)
            if m and "screen" in m.group(1):
                self.tables[address] = m.group(1)
            if Names.plain(name) == WINDOW_MANAGER and kind in "bBdD":
                self.manager = address
        later = [a for a in syms if self.manager is not None and a > self.manager]
        self.size = min(min(later) - self.manager, 0x2000) if later else 0x1400

    def objects(self, copy):
        """{class name: the addresses of its screen objects} the copy's
        window manager points at, or None."""
        where = copy.memory()
        if self.manager is None or where is None:
            return None
        pid, moved = where
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                mem.seek(self.manager + moved)
                data = mem.read(self.size)
                found = {}
                for (pointer,) in struct.iter_unpack("<I", data[:len(data) // 4 * 4]):
                    if pointer < 0x10000:
                        continue
                    try:
                        mem.seek(pointer)
                        word = mem.read(4)
                    except (OSError, ValueError, OverflowError):
                        continue
                    if len(word) == 4:
                        name = self.tables.get(struct.unpack("<I", word)[0] - moved)
                        if name:
                            found.setdefault(name, set()).add(pointer)
                return found
        except OSError:
            return None

    def read(self, copy):
        """The class names of the screens the copy's window manager holds,
        or None."""
        found = self.objects(copy)
        return None if found is None else tuple(sorted(found))


# The title's list of profiles in a copy's memory: the list's
# items in its order, the profile each one stands for, and the item in
# focus. The offsets are those of the matched classes as the port's clang
# lays them out (Microsoft's layout, which is the console's), measured
# with offsetof() through port/probe.py's clang command.
PROFILE_SCREEN_LIST = 0x614       # c_profile_mode_screen::menu (c_profile_mode_list), after c_screen_with_menu
WIDGET_PARENT = 0x10              # c_ui_widget::parent
WIDGET_CHILD = 0x14               # c_ui_widget::child: the list's first item widget
WIDGET_NEXT = 0x18                # c_ui_widget::next
ITEM_DATUM = 0x70                 # c_ui_list_entry::datum_index: the item's datum in the list's pool, or NONE
LIST_POOL = 0x70                  # c_ui_item_list::data: the list's record pool (profile_list_rebuild fills it)
POOL_SIZE = 0x24                  # s_record_pool::size: one datum's bytes
POOL_COUNT = 0x3c                 # s_record_pool::actual_count: the data in use
POOL_DATA = 0x44                  # s_record_pool::data
DATUM_INDEX = 4                   # s_profile_list_datum::index: the profile's file index, NONE for "create new profile"
LIST_ENTRIES = 0x2a8              # c_profile_mode_list::profiles: the shown items' profiles (c_profile_selection_list_base::v24)
LIST_ENTRY_SIZE = 0x248           # s_profile_list_entry
LIST_ENTRY_COUNT = 4              # c_profile_mode_list::get_items: always four
ENTRY_INDEX = 0                   # s_profile_list_cached_entry::index: the profile's file index, or NONE
ENTRY_NAME = 0xc                  # the profile's name, 32 wide characters (settings +0x8)
ENTRY_ACCOUNT = 0x4c              # the account the profile remembers, 16 bytes (settings +0x48: player_slot_remember_gamertag
                                  # writes the gamertag there when a sign-in ends connected, task_succeeded)
WINDOW_FOCUS = 0x34               # c_window_channel::focus (window_manager_get_focused_widget)
# c_window_manager's windows: default_window, windows_5[5], windows_3[5],
# windows_1[5], window_0, window_4 and window_2
MANAGER_WINDOWS = [0x2c] + [0x94 + 0x40 * i for i in range(5)] + [0x1d4 + 0x38 * i for i in range(5)] + \
    [0x2ec + 0x38 * i for i in range(5)] + [0x404, 0x448, 0x610]
NONE_WORD = 0xffffffff
PROFILE_LIST = "c_profile_mode_screen"
# The list of accounts (c_gamertag_select_screen), measured the
# same way: its list (c_gamertag_select_list, a c_ui_item_list like the
# profile list's) is the first member after c_screen_with_menu, and each
# datum of its pool is an s_gamertag_datum (0x74 bytes): a kind, and the
# account's record (XONLINE_USER, the gamertag at +0xc). initialize fills it:
# "Don't sign in" first (kind 0x1023: handle_item signs the profile in
# with no account), then the machine's accounts, then the new account
# item (kind 0x1971: the dashboard's sign-up); focus_signed_in_gamertag
# puts the focus on the account the profile remembers.
PROFILE_ACCOUNTS = "c_gamertag_select_screen"   # the list of accounts (online_open_account_picker), "Don't sign in" first
ACCOUNT_SCREEN_LIST = 0x614       # c_gamertag_select_screen::list
ACCOUNT_DATUM_KIND = 2            # s_gamertag_datum::type
ACCOUNT_DATUM_TAG = 4 + 0xc       # s_gamertag_datum::user (+4), the record's gamertag (+0xc), 16 bytes
ACCOUNT_DATUM_SIZE = 0x74
ACCOUNT_NONE = 0x1023             # "Don't sign in"
ACCOUNT_NEW = 0x1971              # the new account item


class ProfileList:
    """The title's list of profiles (c_profile_mode_screen) as a copy's
    memory holds it. The items are the list's item widgets in their order
    (c_ui_item_list::child, then each one's next), each with its datum in
    the list's pool: the datum's index is a profile's file index, or NONE
    for "create new profile" (profile_list_rebuild). The name and the account a
    profile remembers come from the list's four entries, which
    c_profile_selection_list_base::v24 fills for the items shown. The item in focus is the
    one the focus of a window of the window manager is in
    (c_ui_widget::has_focus_in_subtree: the window's focus or one of its
    parents)."""

    def __init__(self, screens):
        self.screens = screens

    @staticmethod
    def peek(mem, address, size):
        try:
            mem.seek(address)
            data = mem.read(size)
        except (OSError, ValueError, OverflowError):
            return None
        return data if len(data) == size else None

    def word(self, mem, address):
        data = self.peek(mem, address, 4)
        return None if data is None else struct.unpack("<I", data)[0]

    def read(self, copy):
        """{"items": [{"index", "name", "account"}...] in the list's order
        ("index" None for "create new profile"), "focus": the position of
        the item in focus or None, "data": the data the list's pool holds},
        or None when the copy shows no list or it cannot be read."""
        found = self.screens.objects(copy)
        if not found or PROFILE_LIST not in found:
            return None
        where = copy.memory()
        if where is None:
            return None
        pid, moved = where
        screen = min(found[PROFILE_LIST])
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                lst = screen + PROFILE_SCREEN_LIST
                pool = self.word(mem, lst + LIST_POOL)
                if not pool:
                    return None
                size, count, data = (self.word(mem, pool + o) for o in (POOL_SIZE, POOL_COUNT, POOL_DATA))
                raw = self.peek(mem, lst + LIST_ENTRIES, LIST_ENTRY_SIZE * LIST_ENTRY_COUNT)
                if None in (size, count, data, raw) or not 4 <= size <= 0x100:
                    return None
                profiles = {}
                for k in range(LIST_ENTRY_COUNT):
                    e = raw[k * LIST_ENTRY_SIZE:(k + 1) * LIST_ENTRY_SIZE]
                    index = struct.unpack_from("<i", e, ENTRY_INDEX)[0]
                    if index != -1:
                        name = e[ENTRY_NAME:ENTRY_NAME + 64].decode("utf-16-le", "replace").split("\0")[0]
                        account = e[ENTRY_ACCOUNT:ENTRY_ACCOUNT + 16].split(b"\0")[0].decode("ascii", "replace")
                        profiles[index] = (name, account)
                items = []
                widget = self.word(mem, lst + WIDGET_CHILD)
                while widget and len(items) < 16:
                    datum = self.word(mem, widget + ITEM_DATUM)
                    if datum is None:
                        return None
                    if datum != NONE_WORD:
                        value = self.word(mem, data + (datum & 0xffff) * size + DATUM_INDEX)
                        if value is None:
                            return None
                        index = None if value == NONE_WORD else value
                        name, account = profiles.get(index, (None, None)) if index is not None \
                            else ("create new profile", "")
                        items.append({"widget": widget, "index": index, "name": name, "account": account})
                    widget = self.word(mem, widget + WIDGET_NEXT)
                chain = self.focus_chain(mem, moved)
                focus = [i for i, item in enumerate(items) if item["widget"] in chain]
                return {"items": items, "focus": focus[0] if len(focus) == 1 else None, "data": count}
        except OSError:
            return None

    def focus_chain(self, mem, moved):
        """The widgets that are the focus of one of the window manager's
        windows, or hold it (c_ui_widget::has_focus_in_subtree)."""
        chain = set()
        for offset in MANAGER_WINDOWS:
            w = self.word(mem, self.screens.manager + moved + offset + WINDOW_FOCUS)
            for _ in range(32):
                if not w or w in chain:
                    break
                chain.add(w)
                w = self.word(mem, w + WIDGET_PARENT)
        return chain

    @staticmethod
    def describe(view):
        parts = []
        for i, item in enumerate(view["items"]):
            text = item["name"] if item["name"] is not None else "(no name read)"
            if item["index"] is not None:
                text = "%s (%s %d%s)" % (text, "the game's own, cached" if (item["index"] >> 21) & 1 else "file",
                                         item["index"],
                                          ", remembers the account %s" % item["account"] if item["account"] else "")
            parts.append("%d %s%s" % (i + 1, text, " [focus]" if view["focus"] == i else ""))
        return "; ".join(parts) + ("" if view["focus"] is not None else "; the focus not read") + \
            ("" if view["data"] == len(view["items"]) else "; %d in the list's pool" % view["data"])


class AccountList(ProfileList):
    """The list of accounts (c_gamertag_select_screen) as a
    copy's memory holds it: its items in order, each "Don't sign in", an
    account (by its gamertag) or the new account item, and the item in
    focus, read as ProfileList reads the list of profiles."""

    def read(self, copy):
        """{"items": [{"kind": "none" | "account" | "new", "name"}...],
        "focus": its position or None, "data": the data in the pool}, or
        None when the copy shows no list of accounts or it cannot be read."""
        found = self.screens.objects(copy)
        if not found or PROFILE_ACCOUNTS not in found:
            return None
        where = copy.memory()
        if where is None:
            return None
        pid, moved = where
        screen = min(found[PROFILE_ACCOUNTS])
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                lst = screen + ACCOUNT_SCREEN_LIST
                pool = self.word(mem, lst + LIST_POOL)
                if not pool:
                    return None
                size, count, data = (self.word(mem, pool + o) for o in (POOL_SIZE, POOL_COUNT, POOL_DATA))
                if None in (size, count, data) or size != ACCOUNT_DATUM_SIZE:
                    return None
                items = []
                widget = self.word(mem, lst + WIDGET_CHILD)
                while widget and len(items) < 16:
                    datum = self.word(mem, widget + ITEM_DATUM)
                    if datum is None:
                        return None
                    if datum != NONE_WORD:
                        raw = self.peek(mem, data + (datum & 0xffff) * size, size)
                        if raw is None:
                            return None
                        kind = struct.unpack_from("<H", raw, ACCOUNT_DATUM_KIND)[0]
                        tag = raw[ACCOUNT_DATUM_TAG:ACCOUNT_DATUM_TAG + 16].split(b"\0")[0].decode("ascii", "replace")
                        what = "none" if kind == ACCOUNT_NONE else "new" if kind == ACCOUNT_NEW else "account"
                        items.append({"widget": widget, "kind": what,
                                      "name": {"none": "Don't sign in", "new": "the new account item"}.get(what, tag)})
                    widget = self.word(mem, widget + WIDGET_NEXT)
                chain = self.focus_chain(mem, moved)
                focus = [i for i, item in enumerate(items) if item["widget"] in chain]
                return {"items": items, "focus": focus[0] if len(focus) == 1 else None, "data": count}
        except OSError:
            return None

    @staticmethod
    def describe(view):
        return "; ".join("%d %s%s%s" % (i + 1, item["name"], " (account)" if item["kind"] == "account" else "",
                                        " [focus]" if view["focus"] == i else "")
                         for i, item in enumerate(view["items"])) + \
            ("" if view["focus"] is not None else "; the focus not read")


# The multiplayer pause screen's list and the choice dialog,
# measured the same way. The pause screen (c_mp_pause_game_screen, which
# the window manager opens for START in a multiplayer game) has its list
# (c_mp_pause_game_list) as its first member after c_screen_with_menu; the
# list's pool holds an s_list_item_datum (4 bytes, the item at +2) for
# each item the game put in: 0 quit, 1 the player's settings, 2 the
# handicap, 3 change teams (when the game allows it), 4 the squad's
# privacy (the session's leader, on the online service) and 5 end game
# (the session's leader, network_session_manager_is_leader, while the game may end). Its five
# item widgets are the list's own array. The choice dialog
# (c_dialog_choice_screen) keeps the dialog's number and its default
# choice in its base (c_dialog_screen) and its list of two items after it;
# an item's datum is the choice, 0 the first (whose callback the caller
# gave: for dialog 0xaf, the end of the game) and 1 the second (which B
# also chooses).
PAUSE_SCREEN = "c_mp_pause_game_screen"
PAUSE_SCREEN_LIST = 0x614         # c_mp_pause_game_screen::list
PAUSE_DATUM_SIZE = 4              # s_list_item_datum
PAUSE_DATUM_ITEM = 2              # s_list_item_datum::item
PAUSE_ITEMS = 0x88                # c_mp_pause_game_list::items: five widgets of 0x80 bytes
PAUSE_ITEM_COUNT = 5
PAUSE_ITEM_SIZE = 0x80
PAUSE_END_GAME = 5                # mp_pause_game_list_choose_end_game
PAUSE_QUIT = 0                    # mp_pause_game_list_choose_quit
PAUSE_ITEM_NAMES = {0: "quit", 1: "settings", 2: "handicap", 3: "change teams", 4: "squad privacy", 5: "end game"}
DIALOG_SCREEN = "c_dialog_choice_screen"
DIALOG_NUMBER = 0x610             # c_dialog_screen::dialog_id
DIALOG_DEFAULT = 0xe14            # c_dialog_screen::default_choice, a byte: 1 the first choice starts in focus, 2 the second
DIALOG_SCREEN_LIST = 0xe1c        # c_dialog_choice_screen::list
DIALOG_ITEMS = 0x88               # c_dialog_choice_list::items: two widgets of 0x80 bytes
DIALOG_END_GAME = 0xaf            # mp_pause_game_list_choose_end_game's question
DIALOG_QUIT = (0x07, 0x37, 0xa1, 0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5, 0xba, 0xbb, 0xbc, 0xbd, 0xbe)
                                  # mp_pause_game_list_choose_quit's questions: which one depends on the game
                                  # and on who asks; the first choice of each is mp_pause_game_quit_confirmed
DIALOG_LEAVE = 0x98               # c_postgame_statistics_screen::handle_back's, for a machine that does not lead:
                                  # its first choice leaves the game (postgame_on_leave_confirmed: session_lobby_leave_both)
RESULTS_SCREEN = "c_postgame_statistics_screen"   # the post-game statistics; B there takes the leader's session back to the lobby
RESULTS_REVIEW = 0x5ef0           # c_postgame_statistics_screen::is_lobby_review: the screen is the lobby's review of the last
                                  # game (screen 0xb9, postgame_lobby_show_last_game_results), where B only closes it
LOBBY_SCREEN = "c_session_lobby_screen"


class PauseList(ProfileList):
    """The multiplayer pause screen's list (c_mp_pause_game_screen) as a copy's memory holds it: the items its widgets show, in
    order, each by the game's own item number, and the item in focus."""

    def read(self, copy):
        """{"items": [{"item": the game's item number, "name"}...],
        "focus": its position or None, "data": the data in the pool}, or
        None when the copy shows no pause screen or it cannot be read."""
        found = self.screens.objects(copy)
        if not found or PAUSE_SCREEN not in found:
            return None
        where = copy.memory()
        if where is None:
            return None
        pid, moved = where
        screen = min(found[PAUSE_SCREEN])
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                lst = screen + PAUSE_SCREEN_LIST
                pool = self.word(mem, lst + LIST_POOL)
                if not pool:
                    return None
                size, count, data = (self.word(mem, pool + o) for o in (POOL_SIZE, POOL_COUNT, POOL_DATA))
                if None in (size, count, data) or size != PAUSE_DATUM_SIZE:
                    return None
                own = set(lst + PAUSE_ITEMS + k * PAUSE_ITEM_SIZE for k in range(PAUSE_ITEM_COUNT))
                items = []
                widget = self.word(mem, lst + WIDGET_CHILD)
                seen = 0
                while widget and seen < 32:
                    seen += 1
                    if widget in own:
                        datum = self.word(mem, widget + ITEM_DATUM)
                        if datum is None:
                            return None
                        if datum != NONE_WORD:
                            raw = self.peek(mem, data + (datum & 0xffff) * size, size)
                            if raw is None:
                                return None
                            item = struct.unpack_from("<h", raw, PAUSE_DATUM_ITEM)[0]
                            items.append({"widget": widget, "item": item,
                                          "name": PAUSE_ITEM_NAMES.get(item, "item %d" % item)})
                    widget = self.word(mem, widget + WIDGET_NEXT)
                chain = self.focus_chain(mem, moved)
                focus = [i for i, item in enumerate(items) if item["widget"] in chain]
                return {"items": items, "focus": focus[0] if len(focus) == 1 else None, "data": count}
        except OSError:
            return None

    @staticmethod
    def describe(view):
        return "; ".join("%d %s%s" % (i + 1, item["name"], " [focus]" if view["focus"] == i else "")
                         for i, item in enumerate(view["items"])) + \
            ("" if view["focus"] is not None else "; the focus not read") + \
            ("" if view["data"] == len(view["items"]) else "; %d in the list's pool" % view["data"])


class ChoiceDialog(ProfileList):
    """A choice dialog (c_dialog_choice_screen) as a copy's
    memory holds it: the dialog's number, the choice its definition puts
    the focus on, its two items in order (each the choice it stands for,
    0 the first and 1 the second) and the item in focus."""

    def read(self, copy):
        """{"number", "default", "items": [{"choice", "name"}...], "focus":
        its position or None, "data": 2}, or None when the copy shows no
        choice dialog or it cannot be read."""
        found = self.screens.objects(copy)
        if not found or DIALOG_SCREEN not in found:
            return None
        where = copy.memory()
        if where is None:
            return None
        pid, moved = where
        screen = min(found[DIALOG_SCREEN])
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                number = self.word(mem, screen + DIALOG_NUMBER)
                default = self.word(mem, screen + DIALOG_DEFAULT)
                lst = screen + DIALOG_SCREEN_LIST
                if number is None or default is None:
                    return None
                default &= 0xff         # a byte; the three after it are not the definition's
                own = set(lst + DIALOG_ITEMS + k * PAUSE_ITEM_SIZE for k in range(2))
                items = []
                widget = self.word(mem, lst + WIDGET_CHILD)
                seen = 0
                while widget and seen < 32:
                    seen += 1
                    if widget in own:
                        datum = self.word(mem, widget + ITEM_DATUM)
                        if datum is None:
                            return None
                        if datum != NONE_WORD:
                            choice = datum & 0xffff
                            items.append({"widget": widget, "choice": choice,
                                          "name": {0: "the first choice", 1: "the second choice"}.get(
                                              choice, "choice %d" % choice)})
                    widget = self.word(mem, widget + WIDGET_NEXT)
                chain = self.focus_chain(mem, moved)
                focus = [i for i, item in enumerate(items) if item["widget"] in chain]
                return {"number": number, "default": default, "items": items,
                        "focus": focus[0] if len(focus) == 1 else None, "data": 2}
        except OSError:
            return None

    @staticmethod
    def describe(view):
        return "dialog 0x%x (its definition's default choice: %d): " % (view["number"], view["default"]) + \
            "; ".join("%d %s%s" % (i + 1, item["name"], " [focus]" if view["focus"] == i else "")
                      for i, item in enumerate(view["items"])) + \
            ("" if view["focus"] is not None else "; the focus not read")


class ResultsScreen(ProfileList):
    """Whether the results screen a copy shows is the lobby's review of
    the last game: c_postgame_statistics_screen's flag, set
    for screen 0xb9. True or False, or None when the copy shows no
    results screen or it cannot be read."""

    def read(self, copy):
        found = self.screens.objects(copy)
        if not found or RESULTS_SCREEN not in found:
            return None
        where = copy.memory()
        if where is None:
            return None
        try:
            with open("/proc/%d/mem" % where[0], "rb", buffering=0) as mem:
                flag = self.peek(mem, min(found[RESULTS_SCREEN]) + RESULTS_REVIEW, 1)
        except OSError:
            return None
        return None if flag is None else flag != b"\0"


# The session manager's owner state (g_session_lifecycle_state, s_session_states: the
# initialized byte, then the state at +4), read with the screens:
# 1 the pre-game state (the lobby), 2 the game's start, 3 in the
# game, 4 the post-game state (the results), 5 joining. Each change goes
# to <copy>/session.txt and the summary, and the copy's history gets the
# mark "=state N" with the time the state began, for the plans' steps.
SESSION_MANAGER = "g_session_lifecycle_state"
SESSION_STATE = 4                 # s_session_states::state
# whether the copy leads its session, as network_session_manager_is_leader decides
# it: the session (s_session_states::session_a) is live (its state over 2,
# to 8) and its own member is the leader's. A change goes to
# <copy>/session.txt and the summary; while the copy leads, its history has
# the mark "=leads".
SESSION_OBJECT = 0x34             # s_session_states::session_a
SESSION_LIVE = 0x741c             # c_network_game_session::state
SESSION_MEMBER = 0x72d8           # c_network_game_session::local_member_index
SESSION_LEADER = 0x50             # c_network_game_session::leader_index
SESSION_LEADS = "=leads"
# the session's machines, players and game variant (c_network_game_session's
# member_count, player_count and data4db0, the variant's type at +0x44 and its
# team bit at +0x48), and the machine's own controllers (g_player_slots, a
# s_player_slot_view each: the signed-in bit, and the session's user it is).
# Each change goes to <copy>/session.txt and the summary
SESSION_MEMBERS = 0x54
SESSION_PLAYERS = 0x1118
SESSION_TYPE = 0x4db0 + 0x44
SESSION_TEAMS = 0x4db0 + 0x48
SESSION_LIVE_STATES = range(3, 9)
SLOTS = "g_player_slots"
SLOT_SIZE = 0xc70
SLOT_SIGNED_IN = 0x10
# the map the copy has loaded (g_current_game, the game's options: its name)
MAP_OPTIONS = "g_current_game"
MAP_NAME = 0x24                   # its name
SESSION_NAMES = {0: "none", 1: "pre-game (the lobby)", 2: "the game's start", 3: "in the game",
                 4: "post-game (the results)", 5: "joining", 6: "matchmaking"}
SESSION_MARK = "=state %d"
SESSION_IN_GAME = 3
SESSION_POST_GAME = 4
SESSION_PRE_GAME = 1


class Session:
    def __init__(self, image):
        self.address = self.slots = self.options = None
        for address, kind, name in image_symbols(image)[0]:
            plain = Names.plain(name)
            if kind in "bBdD" and plain == SESSION_MANAGER:
                self.address = address
            elif kind in "bBdD" and plain == SLOTS:
                self.slots = address
            elif kind in "bBdD" and plain == MAP_OPTIONS:
                self.options = address

    def house(self, copy):
        """{"members", "players", "type", "teams": the session's, or None
        each while there is none; "local": whether each of the machine's
        four controllers is signed in and a player of the session}, or None
        when the copy cannot be read."""
        where = copy.memory()
        if self.address is None or self.slots is None or where is None:
            return None
        pid, moved = where
        out = {"members": None, "players": None, "type": None, "teams": None, "local": [False] * 4}
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                def word(address):
                    mem.seek(address)
                    data = mem.read(4)
                    return struct.unpack("<i", data)[0] if len(data) == 4 else 0
                base = self.address + moved
                session = word(base + SESSION_OBJECT) & 0xffffffff if word(base) & 0xff else 0
                if session >= 0x10000 and word(session + SESSION_LIVE) in SESSION_LIVE_STATES:
                    out.update(members=word(session + SESSION_MEMBERS), players=word(session + SESSION_PLAYERS),
                               type=word(session + SESSION_TYPE), teams=word(session + SESSION_TEAMS) & 1)
                for i in range(4):
                    slot = self.slots + moved + i * SLOT_SIZE
                    out["local"][i] = bool(word(slot) & SLOT_SIGNED_IN) and word(slot + 4) != -1
        except (OSError, ValueError, OverflowError, struct.error):
            return None
        return out

    def look_house(self, copy, t):
        """Notes the session's machines, players and game type, and the map
        loaded, each time one of them changed."""
        house = self.house(copy)
        if house is None:
            return
        text = "no session" if house["members"] is None else \
            "%d machine%s, %d player%s, game type %d%s" % (
                house["members"], "" if house["members"] == 1 else "s", house["players"],
                "" if house["players"] == 1 else "s", house["type"], " with teams" if house["teams"] else "")
        text += "; this machine's own players: %d" % sum(house["local"])
        if self.options is not None:
            pid, moved = copy.memory()
            try:
                with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                    mem.seek(self.options + moved)
                    at, = struct.unpack("<I", mem.read(4))
                    if at >= 0x10000:
                        mem.seek(at + MAP_NAME)
                        name = mem.read(0x100).split(b"\0")[0].decode("latin-1")
                        if name:
                            text += "; the map loaded: %s" % name.replace("/", "\\").split("\\")[-1]
            except (OSError, struct.error, ValueError, OverflowError):
                pass
        if copy.house_log and copy.house_log[-1][1] == text:
            return
        copy.house_log.append((t, text))
        with open(os.path.join(copy.folder, "session.txt"), "a") as f:
            f.write("%8.1f %s\n" % (t, text))

    def look(self, copy, t, history):
        where = copy.memory()
        if self.address is None or where is None:
            return
        pid, moved = where
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                mem.seek(self.address + moved)
                data = mem.read(SESSION_OBJECT + 4)
                leads = self.leads(mem, data)
        except (OSError, ValueError, OverflowError):
            return
        if len(data) != SESSION_OBJECT + 4:
            return
        seen = history.setdefault(copy.name, {})
        if leads != bool(copy.lead_log and copy.lead_log[-1][1]):
            copy.lead_log.append((t, leads))
            with open(os.path.join(copy.folder, "session.txt"), "a") as f:
                f.write("%8.1f %s\n" % (t, "leads the session" if leads else "does not lead the session"))
        if not leads:
            seen.pop(SESSION_LEADS, None)
        elif SESSION_LEADS not in seen:
            seen[SESSION_LEADS] = t
        state = struct.unpack_from("<i", data, SESSION_STATE)[0] if data[0] else None
        if copy.state_log and copy.state_log[-1][1] == state:
            return
        if state is None and not copy.state_log:
            return
        copy.state_log.append((t, state))
        for name in [n for n in seen if n.startswith("=state ")]:
            del seen[name]
        if state is not None:
            seen[SESSION_MARK % state] = t
        with open(os.path.join(copy.folder, "session.txt"), "a") as f:
            f.write("%8.1f %s\n" % (t, Session.describe(state)))

    @staticmethod
    def leads(mem, data):
        """network_session_manager_is_leader's answer from the session manager's bytes DATA."""
        if len(data) != SESSION_OBJECT + 4 or not data[0]:
            return False
        session, = struct.unpack_from("<I", data, SESSION_OBJECT)
        if session < 0x10000:
            return False
        values = []
        for offset in (SESSION_LIVE, SESSION_MEMBER, SESSION_LEADER):
            mem.seek(session + offset)
            word = mem.read(4)
            if len(word) != 4:
                return False
            values.append(struct.unpack("<i", word)[0])
        return 2 < values[0] <= 8 and values[1] == values[2]

    @staticmethod
    def describe(state):
        return "no session manager" if state is None else "%d %s" % (state, SESSION_NAMES.get(state, ""))


# The results the post-game statistics screen shows, as the
# game keeps them for it (postgame_statistics_build_rows fills them from the game's
# results): the number of players (g_postgame_player_count), the game's type (g_postgame_statistics_game_type)
# and a row for each player (g_postgame_players, s_postgame_player, 0x114 bytes):
# the name at +0 (32 wide characters), the score's text at +0x40 (16), the
# standing at +0x70 and the place's text at +0xe0 (16). Read while a copy
# shows the results screen; each change goes to <copy>/results.txt and the
# summary.
RESULTS_COUNT = "g_postgame_player_count"
RESULTS_TYPE = "g_postgame_statistics_game_type"
RESULTS_ROWS = "g_postgame_players"
RESULTS_ROW_SIZE = 0x114
RESULTS_ROW_NAME = 0
RESULTS_ROW_SCORE = 0x40
RESULTS_ROW_STANDING = 0x70
RESULTS_ROW_PLACE = 0xe0


class Results:
    def __init__(self, image):
        self.where = {}
        for address, kind, name in image_symbols(image)[0]:
            plain = Names.plain(name)
            if kind in "bBdD" and plain in (RESULTS_COUNT, RESULTS_TYPE, RESULTS_ROWS):
                self.where.setdefault(plain, address)

    def look(self, copy, t, shown):
        where = copy.memory()
        if RESULTS_SCREEN not in shown:
            copy.results_shown = False
            return
        if len(self.where) != 3 or where is None:
            return
        pid, moved = where
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                mem.seek(self.where[RESULTS_COUNT] + moved)
                count, = struct.unpack("<i", mem.read(4))
                mem.seek(self.where[RESULTS_TYPE] + moved)
                kind, = struct.unpack("<i", mem.read(4))
                rows = []
                for k in range(max(0, min(count, 16))):
                    mem.seek(self.where[RESULTS_ROWS] + moved + k * RESULTS_ROW_SIZE)
                    raw = mem.read(RESULTS_ROW_SIZE)
                    if len(raw) != RESULTS_ROW_SIZE:
                        return

                    def text(offset, length):
                        return raw[offset:offset + 2 * length].decode("utf-16-le", "replace").split("\0")[0]
                    rows.append("%s (score %s, place %s, standing %d)" % (
                        text(RESULTS_ROW_NAME, 32), text(RESULTS_ROW_SCORE, 16) or "-",
                        text(RESULTS_ROW_PLACE, 16) or "-", struct.unpack_from("<h", raw, RESULTS_ROW_STANDING)[0]))
        except (OSError, ValueError, OverflowError, struct.error):
            return
        line = "%d player%s, game type %d: %s" % (count, "" if count == 1 else "s", kind, "; ".join(rows) or "no row")
        if copy.results_shown and copy.results_log and copy.results_log[-1][1] == line:
            return
        copy.results_shown = True         # each time the screen comes up, and each change while it is shown
        copy.results_log.append((t, line))
        with open(os.path.join(copy.folder, "results.txt"), "a") as f:
            f.write("%8.1f %s\n" % (t, line))
