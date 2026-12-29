// Tests that the game loads at most ten different fonts. The list of the fonts is a text file in maps\fonts on the
// disc.
// It names fonts for up to 11 uses. An eleventh different font is not loaded, and the first one stands in for it.

#include "../../../src/menus_and_screens/text/font_table_startup.cpp"
#include "../network_limits/limits.h"

s_font_loading_storage g_font_loading_storage;
long g_font_index_table[k_font_table_slot_count];
bool g_font_table_load_attempted;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }

static char const *list;
static long loaded, highest;

long async_load_whole_queue_task(char const *, void *buffer, dword, long, long, dword volatile *size, bool *success,
	bool volatile *done)
{
	strcpy((char *)buffer, list);
	*size = strlen(list);
	*success = true;
	*done = true;
	return 0;
}

void font_header_load(long file_index, char const *, bool)
{
	loaded++;
	highest = file_index > highest ? file_index : highest;
}

void async_wait_until_done(bool volatile *, bool) {}
char *font_table_get_name(char *buffer, long) { return strcpy(buffer, "font_table.txt"); }
bool fonts_copy_to_utility_drive(void) { return true; }
char *string_append_suffix(char *text, char const *) { return text; }
void font_cache_initialize(void) {}
void font_cache_pixels_initialize(void) {}

/* The number of different fonts that are loaded for this list. */
static long loads(char const *text)
{
	list = text;
	loaded = 0;
	highest = NONE;
	g_font_table_load_attempted = false;
	fonts_initialize();
	return loaded;
}

static void port_test(void)
{
	limit_check(loads("a\r\nb\r\na\r\nc\r\n") == 3 && g_font_index_table[2] == 0 && g_font_index_table[3] == 2,
		"a font that two uses share is loaded once");
	limit_check(g_font_index_table[4] == k_unused_font_table_slot, "a use without a font has none");
	limit_check(loads("a b c d e f g h i j a") == 10 && g_font_index_table[9] == 9 && g_font_index_table[10] == 0,
		"ten different fonts are loaded");
	limit_check(told == 0, "nothing is said");
	limit_check(loads("a b c d e f g h i j k") == 10 && highest == k_maximum_font_count - 1, "an eleventh one is not");
	limit_check(g_font_index_table[10] == 0 && told == 1, "the first stands in for it, and the limit is told");
}
