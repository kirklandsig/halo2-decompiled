// @flags /O2 /arch:SSE /Gr
/* The start of the fonts: they are copied to the utility drive (z:, room on the hard disk for copies) if needed,
   and the font table is read. It names the font file of each text style (slot), 11 at most. Slots of the same name
   share a file. The header of each file is loaded. There is room for 10: the port uses the first font for an
   eleventh file. */

#include "font_loading_storage.h"
#include "base_definitions.h"
#include "font_loading.h"
#include "files.h"
#include "async.h"
#include "main_globals.h"
#include "party_and_match_sessions.h"
#include <string.h>
#include "font_table_startup.h"
#include "disc_error_overlay.h"
#include "main_requests.h"
#include "string_append.h"
#include "font_character_loading.h"
#include "port_differences.h"

struct s_font_directories
{
	char disc[16];
	char cache[10];
};

extern s_font_directories const g_font_disc_and_cache_directories = { "d:\\maps\\fonts\\", "z:\\fonts\\" };

char const *g_font_cache_directory = g_font_disc_and_cache_directories.cache;
char const *g_font_disc_directory = g_font_disc_and_cache_directories.disc;

/* The language of the font table in use (e_language), or NONE until font_table_get_name checks the disc.
   _language_english selects the default table, font_table.txt. It stands in for the table of the
   game's language if the disc has none. */
long g_language_of_font_table = NONE;

/* Gets the next token of a string and ends it in place, or NULL if there is none. next is set to the text
   after it. */
static inline char *string_next_token(char *string, char const *delimiters, char **next)
{
	char *end = string;
	char *token;

	if (end)
	{
		end += strspn(end, delimiters);
		if (!*end)
			end = NULL;
	}
	token = end;
	if (end)
	{
		end = strpbrk(end, delimiters);
		if (end)
			*end++ = 0;
	}
	*next = end;
	return token;
}

/* Reads the font table, loads a header once for each distinct spelling and sets up the character and pixel caches.
   The console does not check whether the headers fit. The port uses the first font for an extra file.
   Another call clears the slots without refilling them. A failed copy reports a disc error and requests a map
   unload. Loading still proceeds from the utility drive. */
// @retail 0x121fc0
void fonts_initialize(void)
{
	// Later calls clear the slots without refilling them.
	for (long i = 0; i < k_font_table_slot_count; i++)
		g_font_index_table[i] = k_unused_font_table_slot;
	if (!g_font_table_load_attempted)
	{
		memset(g_font_loading_storage.entries, 0, k_maximum_font_count * sizeof(s_font_cache_entry));
		if (!fonts_copy_to_utility_drive())
		{
			// A failed copy requests a map unload.
			g_disc_error_active = true;
			main_globals.has_load_error = true;
			g_main_map_unload_requested = true;
			g_main_map_change_pending = true;
			g_main_map_change_request_time = GetTickCount();
			if (g_session_lifecycle_state.initialized &&
				(g_session_lifecycle_state.state == _session_manager_state_in_game ||
				g_session_lifecycle_state.state == _session_manager_state_in_match))
				network_session_manager_reset();
		}
		// Try the cached table even if the copy failed.
		char path[k_file_path_capacity];
		char table_name[k_file_path_capacity];
		char text[k_font_table_text_size];
		path[0] = 0;
		font_table_get_name(table_name, sizeof(table_name));
		strncpy(path, g_font_cache_directory, sizeof(path));
		path[sizeof(path) - 1] = 0;
		string_append_suffix(path, table_name);
		bool done;
		bool is_loaded;
		dword volatile text_size;
		async_load_whole_queue_task(path, text, sizeof(text) - 1, _async_category_fonts, k_font_waited_read_priority,
			&text_size, &is_loaded, &done);
		async_wait_until_done(&done, false);
		if (is_loaded)
		{
			long slot_count = 0;
			long file_count = 0;
			char *names[k_font_table_slot_count] = { 0 };
			text_size = text_size > sizeof(text) - 1 ? sizeof(text) - 1 : text_size;
			text[text_size] = 0;
			char *next;
			char *token = string_next_token(text, "\t\n\r ", &next);
			while (token)
			{
				if (slot_count < k_font_table_slot_count)
				{
					// Unlike the disc copy, this lookup preserves case.
					long matching_slot = NONE;
					names[slot_count] = token;
					for (long previous_index = 0; previous_index < slot_count; previous_index++)
					{
						if (!strcmp(token, names[previous_index]))
						{
							matching_slot = previous_index;
							break;
						}
					}
					// The console loads an eleventh file past the end of the entries.
					PORT_SET_WITH_NOTE_IF(matching_slot == NONE && file_count >= k_maximum_font_count, matching_slot, 0,
						"the list of fonts names more than 10 files: the first font stands in for the last");
					if (matching_slot != NONE)
						g_font_index_table[slot_count] = g_font_index_table[matching_slot];
					else
					{
						g_font_index_table[slot_count] = file_count;
						font_header_load(file_count, token, true);
						file_count++;
					}
					slot_count++;
				}
				token = string_next_token(next, "\t\n\r ", &next);
			}
		}
		else
		{
			/* This branch does nothing. It stands to match the original's code. */
			do {} while (false);
		}
		g_font_table_load_attempted = true;
	}
	font_cache_initialize();
	font_cache_pixels_initialize();
}
