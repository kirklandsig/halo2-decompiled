"""The screens after a game: which page they show, and the players' places on them."""
from runner.memory import read_word

# Both the results after a game (0x10) and the last game's statistics in the lobby (0xb9)
# use c_postgame_statistics_screen. PAGE_AT locates the focused page pointer. PAGES locates the six pages.
PAGE_AT, PAGES = 0x680, (0x684, 0x1540, 0x23fc, 0x32b8, 0x4178, 0x5034)
RESULTS = (0x10, 0xb9)
# the results' own list: how many players, and for each a record with its place (0 the first; players who tie share one)
ROWS, ROW_COUNT, ROW_SIZE, ROW_STANDING = "g_postgame_players", "g_postgame_player_count", 0x114, 0x70


def results_page(mem, screen):
    """Which of its six pages the results SCREEN (its address) shows, or None."""
    at = read_word(mem, screen + PAGE_AT)
    return next((i + 1 for i, page in enumerate(PAGES) if at == screen + page), None) if at else None
