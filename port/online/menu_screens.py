"""Read a running game's memory for the menu tests.

Start with Screens.objects to find the screens the game shows.
ScreenReader.read calls the reader for a particular screen. The list
readers find the visible items and the one in focus. Session.look tracks
the session state and its leader. Session.log_session_details records the players,
machines, game type and map. Results.look records the post-game results.
Names.where gives a function name for a code address.

Nothing here changes the game's memory. Each reader is made for one image,
since the Linux and Windows programs have their own addresses. The session
and results readers also keep logs on the copy and in its folder."""
import os
import re
import struct
import subprocess

MIN_POINTER = 0x10000            # Ignore small integers where a pointer is expected.
MAX_SYMBOL_OFFSET = 0x100000     # Beyond this, show the address without guessing a function.
MAP_ROW_RE = re.compile(r"^\s*([0-9a-f]{4}):([0-9a-f]{8})\s+(\S+)\s+([0-9a-f]{8,16})\s+\S")
MAP_SECTION_RE = re.compile(r"^\s*([0-9a-f]{4}):([0-9a-f]{8})\s+([0-9a-f]+)H\s+(\S+)\s+(CODE|DATA)\s*$")
MAP_BASE_RE = re.compile(r"^\s*Preferred load address is ([0-9a-fA-F]+)")


def map_symbols(map_file):
    """Return the symbol rows and preferred load address from a Windows
    linker map file (/MAP).

    Each public or static symbol outside section 0000 gives one row (address, kind, name).
    Addresses assume the preferred load address. Rows are in address order.

    The kind uses nm's letters. T means code, D means .data or .bss,
    and R means any other or unknown section.

    Remove the leading underscore that 32-bit COFF adds to C names so
    they match the ELF names. Leave import names beginning with '__imp_',
    C++ names beginning with '?' and fast-call names beginning with '@'
    unchanged."""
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
    its Wine process, which may be separate from the launcher."""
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
        # named by the first plain name in the alphabet. The count is
        # the number of distinct plain names.
        self.folded = {}
        if image.endswith(".exe"):
            for a, n in self.syms:
                self.folded.setdefault(a, set()).add(self.plain(n))
            self.folded = dict((a, sorted(v)) for a, v in self.folded.items() if len(v) > 1)

    @staticmethod
    def plain(name):
        # Give class::member or the function's name without the
        # compiler's decoration, or the name as it is in any other form.
        # Microsoft's form is ?member@class@@... or ?function@@..., with
        # '@' as it is or as '~', one of the characters link.py can put in
        # its place. A C name can have an underscore in front and '@' or
        # '~' with a number at its end.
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
        if address - base > MAX_SYMBOL_OFFSET:
            return "0x%08x" % address
        if base in self.folded:
            return "%s+0x%x (one code for %d functions)" % (self.folded[base][0], address - base,
                                                           len(self.folded[base]))
        return "%s+0x%x" % (self.plain(name), address - base)


# nm marks writable data with B or D and read-only data with R.
WRITABLE_DATA_KINDS = "bBdD"
ALL_DATA_KINDS = WRITABLE_DATA_KINDS + "rR"


def matching_data_symbols(image, wanted, kinds):
    """Yield plain names and addresses in image order, including duplicate names."""
    for address, kind, name in image_symbols(image)[0]:
        if kind in kinds:
            plain = Names.plain(name)
            if plain in wanted:
                yield plain, address


def first_data_addresses(image, wanted, kinds):
    """Return the first matching address for each name the results reader or fighter needs."""
    addresses = {}
    for name, address in matching_data_symbols(image, wanted, kinds):
        addresses.setdefault(name, address)
    return addresses


class ShortRead(Exception):
    """The copy returned fewer bytes than the field requires."""


MEMORY_READ_ERRORS = (OSError, ValueError, OverflowError, ShortRead)


def read_exact(mem, address, size):
    """Read one complete field, distinguishing a short read from an I/O error."""
    mem.seek(address)
    data = mem.read(size)
    if len(data) != size:
        raise ShortRead
    return data


def read_word(mem, address, fmt="<I"):
    """Read a 32-bit word, unsigned for pointers and indices or signed with '<i'."""
    return struct.unpack(fmt, read_exact(mem, address, 4))[0]


# ---------------------------------------------------------------- screens

WINDOW_MANAGER = "g_window_manager"         # the game's window manager (include/menus_and_screens/window_channels.h)
MANAGER_READ_LIMIT = 0x2000
MANAGER_READ_DEFAULT = 0x1400     # bytes to read when no symbol follows the manager
VTABLE_RE = re.compile(r"^\?\?_7([A-Za-z_]\w*)[@~][@~]6B[@~]$")


class Screens:
    """The screens a copy shows, read from its memory as link.py's sampler
    reads a run's (the parent may read /proc/PID/mem): objects the window
    manager points at whose tables of virtual functions name a class with
    'screen' in its name in the image's symbols."""

    def __init__(self, image):
        self.tables = {}
        self.manager = None
        syms = []
        for address, kind, name in image_symbols(image)[0]:
            syms.append(address)
            m = VTABLE_RE.match(name)
            if m and "screen" in m.group(1):
                self.tables[address] = m.group(1)
            if Names.plain(name) == WINDOW_MANAGER and kind in WRITABLE_DATA_KINDS:
                self.manager = address
        later = [a for a in syms if self.manager is not None and a > self.manager]
        self.size = min(min(later) - self.manager, MANAGER_READ_LIMIT) if later else MANAGER_READ_DEFAULT

    def objects(self, copy):
        """{class name: the addresses of its screen objects} the copy's
        window manager points at, or None."""
        process = copy.memory()
        if self.manager is None or process is None:
            return None
        pid, load_offset = process
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                mem.seek(self.manager + load_offset)
                data = mem.read(self.size)
                found = {}
                for (pointer,) in struct.iter_unpack("<I", data[:len(data) // 4 * 4]):
                    if pointer < MIN_POINTER:
                        continue
                    try:
                        table = read_word(mem, pointer)
                    except MEMORY_READ_ERRORS:
                        continue
                    name = self.tables.get(table - load_offset)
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


# A screen's widgets and lists in a copy's memory. These offsets, and those of
# each screen below, are the matched classes' as the port's clang lays them out
# (Microsoft's layout, which is the console's), measured with offsetof()
# through port/probe.py's clang command.
WIDGET_PARENT = 0x10              # c_ui_widget::parent
WIDGET_CHILD = 0x14               # c_ui_widget::child: the list's first item widget
WIDGET_NEXT = 0x18                # c_ui_widget::next
ITEM_WIDGET_SIZE = 0x80           # c_ui_list_entry, shared by the pause list and choice dialog
ITEM_DATUM = 0x70                 # c_ui_list_entry::datum_index: the item's datum in the list's pool, or NONE
LIST_POOL = 0x70                  # c_ui_item_list::data: the list's record pool
POOL_SIZE = 0x24                  # s_record_pool::size: one datum's bytes
POOL_COUNT = 0x3c                 # s_record_pool::actual_count: the data in use
POOL_DATA = 0x44                  # s_record_pool::data
WINDOW_FOCUS = 0x34               # c_channel_window::focus (window_manager_get_focused_widget)
# c_window_manager's windows: background_window, menu_windows[5], submenu_windows[5],
# dialog_windows[5], priority_dialog_window, online_menu_window and keyboard_window
MANAGER_WINDOWS = [0x2c] + [0x94 + 0x40 * i for i in range(5)] + [0x1d4 + 0x38 * i for i in range(5)] + \
    [0x2ec + 0x38 * i for i in range(5)] + [0x404, 0x448, 0x610]
NONE_WORD = 0xffffffff
WIDGETS_MOST = 32                 # a list has fewer: more of them is a chain that was read while it changed


def has_focused_item(view):
    """Return True when the list has visible items and one of them has focus."""
    return view is not None and bool(view["items"]) and view["focus"] is not None


class ScreenReader:
    """Read the screen of one class from a copy's memory. A subclass sets SCREEN to
    the class name and has look(mem, load_offset, screen). read calls look with the open
    memory, the number to add to a symbol's address (Copy.memory) and the address of
    the screen object, and returns what look gives.

    The screen's list has
    an item widget for each visible item, in order (c_ui_item_list::child, then each
    one's next), and each has its datum in the list's pool. The item in focus is
    the one the focus of a window of the window manager is in
    (c_ui_widget::has_focus_in_subtree: the window's focus or one of its
    parents)."""

    SCREEN = None

    def __init__(self, screens):
        self.screens = screens

    def read(self, copy):
        """What look gives, or None when the copy does not show the screen or it
        cannot be read."""
        found = self.screens.objects(copy)
        process = copy.memory()
        if not found or self.SCREEN not in found or process is None:
            return None
        pid, load_offset = process
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                return self.look(mem, load_offset, min(found[self.SCREEN]))
        except MEMORY_READ_ERRORS:
            return None

    def pool(self, mem, lst):
        """(the bytes of one datum, how many data are in use, where they are) in
        a list's pool."""
        pool = read_word(mem, lst + LIST_POOL)
        return tuple(read_word(mem, pool + o) for o in (POOL_SIZE, POOL_COUNT, POOL_DATA))

    def widgets(self, mem, lst, own=None):
        """(the widget, its datum's place in the pool) of each item, in order;
        with OWN of those widgets alone."""
        out, widget = [], read_word(mem, lst + WIDGET_CHILD)
        for _ in range(WIDGETS_MOST):
            if not widget:
                break
            if own is None or widget in own:
                datum = read_word(mem, widget + ITEM_DATUM)
                if datum != NONE_WORD:
                    out.append((widget, datum & 0xffff))
            widget = read_word(mem, widget + WIDGET_NEXT)
        return out

    def focus_chain(self, mem, load_offset):
        """The widgets that are the focus of one of the window manager's
        windows, or hold it."""
        chain = set()
        for offset in MANAGER_WINDOWS:
            at = self.screens.manager + load_offset + offset + WINDOW_FOCUS
            for _ in range(WIDGETS_MOST):
                try:
                    widget = read_word(mem, at)
                except MEMORY_READ_ERRORS:
                    break
                if not widget or widget in chain:
                    break
                chain.add(widget)
                at = widget + WIDGET_PARENT
        return chain

    def view(self, mem, load_offset, items, **more):
        """The items, the position of the one in focus or None, and MORE."""
        chain = self.focus_chain(mem, load_offset)
        focus = [i for i, item in enumerate(items) if item["widget"] in chain]
        return dict(more, items=items, focus=focus[0] if len(focus) == 1 else None)

    @staticmethod
    def pool_note(view):
        """Show the pool count if it differs from the number of visible items."""
        return "" if view["data"] == len(view["items"]) else "; %d in the list's pool" % view["data"]

    @staticmethod
    def describe_items(view, words):
        """WORDS of each item, with its number and the focus."""
        return "; ".join("%d %s%s" % (i + 1, words(item), " [focus]" if view["focus"] == i else "")
                         for i, item in enumerate(view["items"])) + \
            ("" if view["focus"] is not None else "; the focus not read")


# The title's list of profiles
PROFILE_LIST = "c_profile_mode_screen"
PROFILE_SCREEN_LIST = 0x614       # c_profile_mode_screen::menu (c_profile_mode_list), after c_screen_with_menu
PROFILE_CACHED_FLAG = 1 << 21     # saved_game_list_by_type marks cached file locations
PROFILE_DATUM_MIN_SIZE = 4
PROFILE_DATUM_MAX_SIZE = 0x100
DATUM_INDEX = 4                   # s_profile_list_datum::file_index, NONE for "create new profile"
LIST_ENTRIES = 0x2a8              # c_profile_mode_list::profiles: the shown items' profiles (refresh_cached_records)
LIST_ENTRY_SIZE = 0x248           # s_profile_list_entry
LIST_ENTRY_COUNT = 4              # c_profile_mode_list::get_companion_entries: always four
ENTRY_INDEX = 0                   # s_profile_list_cached_entry::profile_index: the profile's file index, or NONE
ENTRY_NAME = 0xc                  # the profile's name, 32 wide characters (settings +0x8)
ENTRY_ACCOUNT = 0x4c              # the account the profile remembers, 16 bytes (settings +0x48: player_slot_remember_gamertag
                                  # writes the gamertag there when a sign-in ends connected, task_succeeded)
# The list of accounts (c_gamertag_select_screen): its list
# (c_gamertag_select_list, a c_ui_item_list like the profile list's) is the
# first member after c_screen_with_menu, and each datum of its pool is an s_gamertag_datum (0x74 bytes): a kind, and the
# account's record (XONLINE_USER, the gamertag at +0xc). initialize fills it:
# "Don't sign in" first if no controller has an online account (kind 0x1023:
# handle_item allows offline sign-in unless online play is required), then
# the machine's accounts, then the new account
# item (kind 0x1971: the dashboard's sign-up); focus_signed_in_gamertag
# puts the focus on the account the profile remembers.
PROFILE_ACCOUNTS = "c_gamertag_select_screen"   # the list of accounts (online_open_account_picker)
ACCOUNT_SCREEN_LIST = 0x614       # c_gamertag_select_screen::list
ACCOUNT_DATUM_KIND = 2            # s_gamertag_datum::type
ACCOUNT_DATUM_TAG = 4 + 0xc       # s_gamertag_datum::user (+4), the record's gamertag (+0xc), 16 bytes
ACCOUNT_DATUM_SIZE = 0x74
ACCOUNT_NONE = 0x1023             # "Don't sign in"
ACCOUNT_NEW = 0x1971              # the new account item


def read_wide_text(record, offset, characters):
    """Read a field of UTF-16 code units up to its first zero or its end."""
    return record[offset:offset + 2 * characters].decode("utf-16-le", "replace").split("\0")[0]


def read_gamertag(record, offset):
    """Read the account name up to the first zero or the end of its 16-byte field."""
    return record[offset:offset + 16].split(b"\0")[0].decode("ascii", "replace")


def is_cached_profile_index(index):
    """Return True for a profile in the game's cache, such as Default."""
    return bool(index & PROFILE_CACHED_FLAG)


def create_profile_position(items):
    """Return the first visible "create new profile" position, or None if absent."""
    return next((i for i, item in enumerate(items) if item["index"] is None), None)


class ProfileList(ScreenReader):
    """The title's list of profiles. A datum's index is a profile's file index, or
    NONE for "create new profile" (profile_list_rebuild). The name and the account
    a profile remembers come from the list's four entries, which
    c_profile_selection_list_base::refresh_cached_records fills for the items shown."""

    SCREEN = PROFILE_LIST

    def look(self, mem, load_offset, screen):
        """{"items": [{"index", "name", "account"}...] in the list's order
        ("index" None for "create new profile"), "focus", "data": how many data
        the list's pool holds}."""
        lst = screen + PROFILE_SCREEN_LIST
        size, count, data = self.pool(mem, lst)
        if not PROFILE_DATUM_MIN_SIZE <= size <= PROFILE_DATUM_MAX_SIZE:
            return None
        profiles, items = self.profiles(mem, lst), []
        for widget, datum in self.widgets(mem, lst):
            index = read_word(mem, data + datum * size + DATUM_INDEX)
            if index == NONE_WORD:
                index, name, account = None, "create new profile", ""
            else:
                name, account = profiles.get(index, (None, None))
            items.append({"widget": widget, "index": index, "name": name, "account": account})
        return self.view(mem, load_offset, items, data=count)

    def profiles(self, mem, lst):
        """{file index: (name, the account it remembers)} of the list's entries."""
        out = {}
        for k in range(LIST_ENTRY_COUNT):
            entry = read_exact(mem, lst + LIST_ENTRIES + k * LIST_ENTRY_SIZE, LIST_ENTRY_SIZE)
            index = struct.unpack_from("<I", entry, ENTRY_INDEX)[0]
            if index != NONE_WORD:
                out[index] = (read_wide_text(entry, ENTRY_NAME, 32), read_gamertag(entry, ENTRY_ACCOUNT))
        return out

    @classmethod
    def describe(cls, view):
        def words(item):
            name = item["name"] if item["name"] is not None else "(no name read)"
            if item["index"] is None:
                return name
            source = "the game's own, cached" if is_cached_profile_index(item["index"]) else "file"
            account = ", remembers the account %s" % item["account"] if item["account"] else ""
            return "%s (%s %d%s)" % (name, source, item["index"], account)
        return cls.describe_items(view, words) + cls.pool_note(view)


class AccountList(ScreenReader):
    """The visible items of the account list: "Don't sign in" when offered,
    the accounts by their gamertags, and the new account item."""

    SCREEN = PROFILE_ACCOUNTS

    def look(self, mem, load_offset, screen):
        """{"items": [{"kind": "none" | "account" | "new", "name"}...], "focus",
        "data": how many data the pool holds}."""
        lst = screen + ACCOUNT_SCREEN_LIST
        size, count, data = self.pool(mem, lst)
        if size != ACCOUNT_DATUM_SIZE:
            return None
        items = []
        for widget, datum in self.widgets(mem, lst):
            raw = read_exact(mem, data + datum * size, size)
            kind = {ACCOUNT_NONE: "none", ACCOUNT_NEW: "new"}.get(struct.unpack_from("<H", raw, ACCOUNT_DATUM_KIND)[0], "account")
            tag = read_gamertag(raw, ACCOUNT_DATUM_TAG)
            items.append({"widget": widget, "kind": kind,
                          "name": {"none": "Don't sign in", "new": "the new account item"}.get(kind, tag)})
        return self.view(mem, load_offset, items, data=count)

    @classmethod
    def describe(cls, view):
        return cls.describe_items(view, lambda item: item["name"] + (" (account)" if item["kind"] == "account" else ""))


# The multiplayer pause screen's list and the choice dialog. The pause screen (c_mp_pause_game_screen, which
# the window manager opens for START in a multiplayer game) has its list
# (c_mp_pause_game_list) as its first member after c_screen_with_menu; the
# list's pool holds an s_list_item_record (4 bytes, the item at +2) for
# each item the game put in: 0 quit, 1 the player's settings, 2 the
# handicap, 3 change teams (when the game allows it), 4 the squad's
# privacy (the session's leader, on System Link or the online service) and 5 end game
# (the session's leader, network_session_manager_is_leader, while the game may end). Its five
# item widgets are the list's own array. The choice dialog
# (c_dialog_choice_screen) keeps the dialog's number and its default
# choice in its base (c_dialog_screen) and its list of two items after it;
# an item's datum is the choice, 0 the first (whose callback the caller
# gave: for dialog 0xaf, the end of the game) and 1 the second (which B
# also chooses).
PAUSE_SCREEN = "c_mp_pause_game_screen"
PAUSE_SCREEN_LIST = 0x614         # c_mp_pause_game_screen::list
PAUSE_DATUM_SIZE = 4              # s_list_item_record
PAUSE_DATUM_ITEM = 2              # s_list_item_record::item
PAUSE_ITEMS = 0x88                # c_mp_pause_game_list::items: five widgets of 0x80 bytes
PAUSE_ITEM_COUNT = 5
PAUSE_END_GAME = 5                # mp_pause_game_list_choose_end_game
PAUSE_QUIT = 0                    # mp_pause_game_list_choose_quit
PAUSE_ITEM_NAMES = {0: "quit", 1: "settings", 2: "handicap", 3: "change teams", 4: "squad privacy", 5: "end game"}
DIALOG_SCREEN = "c_dialog_choice_screen"
DIALOG_NUMBER = 0x610             # c_dialog_screen::dialog_id
DIALOG_DEFAULT = 0xe14            # c_dialog_screen::default_choice, a byte: 1 the first choice starts in focus, 2 the second
DIALOG_SCREEN_LIST = 0xe1c        # c_dialog_choice_screen::list
DIALOG_ITEMS = 0x88               # c_dialog_choice_list::items: two widgets of 0x80 bytes
DIALOG_ITEM_COUNT = 2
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


class PauseList(ScreenReader):
    """The multiplayer pause screen's list: the items its own widgets show, each
    by the game's item number."""

    SCREEN = PAUSE_SCREEN

    def look(self, mem, load_offset, screen):
        """{"items": [{"item": the game's item number, "name"}...], "focus",
        "data": how many data the pool holds}."""
        lst = screen + PAUSE_SCREEN_LIST
        size, count, data = self.pool(mem, lst)
        if size != PAUSE_DATUM_SIZE:
            return None
        items = []
        own = [lst + PAUSE_ITEMS + k * ITEM_WIDGET_SIZE for k in range(PAUSE_ITEM_COUNT)]
        for widget, datum in self.widgets(mem, lst, own):
            item = struct.unpack_from("<h", read_exact(mem, data + datum * size, size), PAUSE_DATUM_ITEM)[0]
            items.append({"widget": widget, "item": item, "name": PAUSE_ITEM_NAMES.get(item, "item %d" % item)})
        return self.view(mem, load_offset, items, data=count)

    @classmethod
    def describe(cls, view):
        return cls.describe_items(view, lambda item: item["name"]) + cls.pool_note(view)


class ChoiceDialog(ScreenReader):
    """A choice dialog: its number, the choice its definition puts the focus on,
    and its two items in order, each by the choice it stands for (0 the first
    and 1 the second)."""

    SCREEN = DIALOG_SCREEN

    def look(self, mem, load_offset, screen):
        """{"number", "default", "items": [{"choice", "name"}...], "focus"}."""
        lst = screen + DIALOG_SCREEN_LIST
        own = [lst + DIALOG_ITEMS + k * ITEM_WIDGET_SIZE for k in range(DIALOG_ITEM_COUNT)]
        items = [{"widget": widget, "choice": choice,
                  "name": {0: "the first choice", 1: "the second choice"}.get(choice, "choice %d" % choice)}
                 for widget, choice in self.widgets(mem, lst, own)]
        return self.view(mem, load_offset, items, number=read_word(mem, screen + DIALOG_NUMBER),
                         default=read_exact(mem, screen + DIALOG_DEFAULT, 1)[0])

    @classmethod
    def describe(cls, view):
        return "dialog 0x%x (its definition's default choice: %d): " % (view["number"], view["default"]) + \
            cls.describe_items(view, lambda item: item["name"])


class ResultsScreen(ScreenReader):
    """Whether the results screen a copy shows is the lobby's review of the last
    game: c_postgame_statistics_screen's flag, set for screen 0xb9."""

    SCREEN = RESULTS_SCREEN

    def look(self, mem, load_offset, screen):
        return read_exact(mem, screen + RESULTS_REVIEW, 1) != b"\0"


# The session manager's owner state (g_session_lifecycle_state, s_session_states: the
# initialized byte, then the state at +4), read with the screens:
# 1 the pre-game state (the lobby), 2 the game's start, 3 in the
# game, 4 the post-game state (the results), 5 joining. Each change goes
# to <copy>/session.txt and the summary, and the copy's history gets the
# mark "=state N" with the time the state was first seen, for the plans' steps.
SESSION_MANAGER = "g_session_lifecycle_state"
SESSION_INITIALIZED = 0           # s_session_states::initialized, one byte
SESSION_STATE = 4                 # s_session_states::state
# whether the copy leads its session, as network_session_manager_is_leader decides
# it: the session (s_session_states::party_session) is live (its state over 2,
# to 8) and its own member is the leader's. A change goes to
# <copy>/session.txt and the summary; while the copy leads, its history has
# the mark "=leads".
SESSION_OBJECT = 0x34             # s_session_states::party_session
SESSION_LIVE = 0x741c             # c_network_game_session::state
SESSION_MEMBER = 0x72d8           # c_network_game_session::local_member_index
SESSION_LEADER = 0x50             # c_network_game_session::leader_index
SESSION_LEADS = "=leads"
# the session's machines, players and game variant (c_network_game_session's
# member_count, player_count and multiplayer_rules, the variant's type at +0x44
# and its team bit at +0x48), and the machine's own controllers (g_player_slots, a
# s_player_slot_view each: the signed-in bit, and the session's user it is).
# Only the count of signed-in controllers with a session user index goes
# into the log. Each change in the logged details goes to <copy>/session.txt
# and the summary.
SESSION_MEMBERS = 0x54
SESSION_PLAYERS = 0x1118
SESSION_TYPE = 0x4db0 + 0x44
SESSION_TEAMS = 0x4db0 + 0x48
SESSION_LIVE_STATES = range(3, 9)
SLOTS = "g_player_slots"
SLOT_SIZE = 0xc70
SLOT_SIGNED_IN = 0x10
SLOT_USER_INDEX = 4
# the map the copy has loaded (g_current_game, the game's options: its name)
MAP_OPTIONS = "g_current_game"
MAP_NAME = 0x24                   # its name
MAP_NAME_BYTES = 0x100
SESSION_PRE_GAME = 1
SESSION_IN_GAME = 3
SESSION_POST_GAME = 4
SESSION_NAMES = {0: "none", SESSION_PRE_GAME: "pre-game (the lobby)", 2: "the game's start",
                 SESSION_IN_GAME: "in the game", SESSION_POST_GAME: "post-game (the results)",
                 5: "joining", 6: "matchmaking"}
SESSION_MARK_PREFIX = "=state "
SESSION_MARK = SESSION_MARK_PREFIX + "%d"


def session_state(seen):
    """The session's owner state among what a copy shows (HISTORY's marks), or
    None when it was not read."""
    marks = [name for name in seen if name.startswith(SESSION_MARK_PREFIX)]
    return int(marks[0].split()[1]) if marks else None


def append_session_line(copy, t, text):
    """Append one timestamped change to the copy's session log."""
    with open(os.path.join(copy.folder, "session.txt"), "a") as f:
        f.write("%8.1f %s\n" % (t, text))


class Session:
    def __init__(self, image):
        # The session manager and its globals use the last writable match.
        wanted = (SESSION_MANAGER, SLOTS, MAP_OPTIONS)
        addresses = dict(matching_data_symbols(image, wanted, WRITABLE_DATA_KINDS))
        self.address = addresses.get(SESSION_MANAGER)
        self.slots = addresses.get(SLOTS)
        self.options = addresses.get(MAP_OPTIONS)

    def read_session_details(self, copy):
        """Return the session details and the status of the four local controllers.
        The fields "members", "players", "type" and "teams" are None when
        there is no live session. Each entry in "local" says whether that
        controller is signed in and has a local session user index.

        Return None if the required addresses or process are unavailable
        or a read raises an error. A read that returns fewer than four
        bytes supplies zero for that word."""
        process = copy.memory()
        if self.address is None or self.slots is None or process is None:
            return None
        pid, load_offset = process
        out = {"members": None, "players": None, "type": None, "teams": None, "local": [False] * 4}
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                def word(address):
                    """Only the session details treat a short word as zero."""
                    try:
                        return read_word(mem, address, "<i")
                    except ShortRead:
                        return 0

                base = self.address + load_offset
                initialized = word(base + SESSION_INITIALIZED) & 0xff
                session = word(base + SESSION_OBJECT) & 0xffffffff if initialized else 0
                if session >= MIN_POINTER and word(session + SESSION_LIVE) in SESSION_LIVE_STATES:
                    out.update(members=word(session + SESSION_MEMBERS), players=word(session + SESSION_PLAYERS),
                               type=word(session + SESSION_TYPE), teams=word(session + SESSION_TEAMS) & 1)
                for i in range(4):
                    slot = self.slots + load_offset + i * SLOT_SIZE
                    out["local"][i] = bool(word(slot) & SLOT_SIGNED_IN) and word(slot + SLOT_USER_INDEX) != -1
        except (OSError, ValueError, OverflowError, struct.error):
            return None
        return out

    def log_session_details(self, copy, t):
        """Notes the session's machines, players and game type, and the map
        loaded, each time one of them changed."""
        details = self.read_session_details(copy)
        if details is None:
            return
        text = "no session" if details["members"] is None else \
            "%d machine%s, %d player%s, game type %d%s" % (
                details["members"], "" if details["members"] == 1 else "s", details["players"],
                "" if details["players"] == 1 else "s", details["type"], " with teams" if details["teams"] else "")
        text += "; this machine's own players: %d" % sum(details["local"])
        if self.options is not None:
            pid, load_offset = copy.memory()
            try:
                with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                    at = read_word(mem, self.options + load_offset)
                    if at >= MIN_POINTER:
                        mem.seek(at + MAP_NAME)
                        name = mem.read(MAP_NAME_BYTES).split(b"\0")[0].decode("latin-1")
                        if name:
                            text += "; the map loaded: %s" % name.replace("/", "\\").split("\\")[-1]
            except MEMORY_READ_ERRORS:
                pass
        if copy.session_details_log and copy.session_details_log[-1][1] == text:
            return
        copy.session_details_log.append((t, text))
        append_session_line(copy, t, text)

    def look(self, copy, t, history):
        """Note whether the copy leads its session, and the session's owner
        state, each time one of them changes. The copy's entry in history has
        the marks "=leads" and "=state N" while they hold, each with the time
        it was first seen. The changes go to copy.lead_log, copy.state_log and
        session.txt. An I/O error while reading memory or an incomplete
        manager read changes nothing.
        A short read of a leadership field counts as not leading."""
        process = copy.memory()
        if self.address is None or process is None:
            return
        pid, load_offset = process
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                mem.seek(self.address + load_offset)
                data = mem.read(SESSION_OBJECT + 4)
                leads = self.leads(mem, data)
        except (OSError, ValueError, OverflowError):
            return
        if len(data) != SESSION_OBJECT + 4:
            return
        seen = history.setdefault(copy.name, {})
        if leads != bool(copy.lead_log and copy.lead_log[-1][1]):
            copy.lead_log.append((t, leads))
            append_session_line(copy, t, "leads the session" if leads else "does not lead the session")
        if not leads:
            seen.pop(SESSION_LEADS, None)
        elif SESSION_LEADS not in seen:
            seen[SESSION_LEADS] = t
        state = struct.unpack_from("<i", data, SESSION_STATE)[0] if data[SESSION_INITIALIZED] else None
        if copy.state_log and copy.state_log[-1][1] == state:
            return
        if state is None and not copy.state_log:
            return
        copy.state_log.append((t, state))
        for name in [n for n in seen if n.startswith(SESSION_MARK_PREFIX)]:
            del seen[name]
        if state is not None:
            seen[SESSION_MARK % state] = t
        append_session_line(copy, t, Session.describe(state))

    @staticmethod
    def leads(mem, data):
        """Return True if this copy is the leader of a live session.

        Use the same test as network_session_manager_is_leader. Read the
        session pointer from the manager's bytes in data and compare the
        local member index with the leader index. Return False if the
        manager is not initialized, the pointer is too small or a read
        gives too few bytes."""
        if len(data) != SESSION_OBJECT + 4 or not data[SESSION_INITIALIZED]:
            return False
        session, = struct.unpack_from("<I", data, SESSION_OBJECT)
        if session < MIN_POINTER:
            return False
        try:
            state = read_word(mem, session + SESSION_LIVE, "<i")
            member = read_word(mem, session + SESSION_MEMBER, "<i")
            leader = read_word(mem, session + SESSION_LEADER, "<i")
        except ShortRead:
            return False
        return state in SESSION_LIVE_STATES and member == leader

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
RESULTS_SYMBOLS = (RESULTS_COUNT, RESULTS_TYPE, RESULTS_ROWS)
RESULTS_ROW_SIZE = 0x114
RESULTS_MAX_PLAYERS = 16
RESULTS_ROW_NAME = 0
RESULTS_ROW_SCORE = 0x40
RESULTS_ROW_STANDING = 0x70
RESULTS_ROW_PLACE = 0xe0


class Results:
    def __init__(self, image):
        self.addresses = first_data_addresses(image, RESULTS_SYMBOLS, WRITABLE_DATA_KINDS)

    def look(self, copy, t, shown):
        """Log the results on opening the screen and whenever the results text changes.
        The text includes the player count, game type and each player's name, score, place and standing."""
        process = copy.memory()
        if RESULTS_SCREEN not in shown:
            copy.results_shown = False
            return
        if len(self.addresses) != len(RESULTS_SYMBOLS) or process is None:
            return
        pid, load_offset = process
        try:
            with open("/proc/%d/mem" % pid, "rb", buffering=0) as mem:
                count = read_word(mem, self.addresses[RESULTS_COUNT] + load_offset, "<i")
                kind = read_word(mem, self.addresses[RESULTS_TYPE] + load_offset, "<i")
                rows = []
                for k in range(min(count, RESULTS_MAX_PLAYERS)):
                    address = self.addresses[RESULTS_ROWS] + load_offset + k * RESULTS_ROW_SIZE
                    raw = read_exact(mem, address, RESULTS_ROW_SIZE)
                    rows.append("%s (score %s, place %s, standing %d)" % (
                        read_wide_text(raw, RESULTS_ROW_NAME, 32), read_wide_text(raw, RESULTS_ROW_SCORE, 16) or "-",
                        read_wide_text(raw, RESULTS_ROW_PLACE, 16) or "-", struct.unpack_from("<h", raw, RESULTS_ROW_STANDING)[0]))
        except (OSError, ValueError, OverflowError, ShortRead, struct.error):
            return
        line = "%d player%s, game type %d: %s" % (count, "" if count == 1 else "s", kind, "; ".join(rows) or "no row")
        if copy.results_shown and copy.results_log and copy.results_log[-1][1] == line:
            return
        copy.results_shown = True         # each time the screen comes up, and each change while it is shown
        copy.results_log.append((t, line))
        with open(os.path.join(copy.folder, "results.txt"), "a") as f:
            f.write("%8.1f %s\n" % (t, line))
