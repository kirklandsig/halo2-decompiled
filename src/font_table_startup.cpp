// @flags /O2 /arch:SSE /Gr
/* The start of the fonts: they are copied to the utility drive, the font table is read, and the header of
   each font that it names is loaded. */

#include "font_loading_storage.h"
#include "base_definitions.h"
#include "font_loading.h"
#include "async.h"
#include "main_globals.h"
#include "party_and_match_sessions.h"
#include <string.h>

extern bool g_fonts_loaded;
extern bool g_disc_error_active;
extern bool g_main_map_unload_requested;
extern bool g_main_map_change_pending;
extern dword g_main_map_change_request_time;

struct s_font_directories
{
	char disc[16];
	char cache[10];
};

extern s_font_directories const g_font_disc_and_cache_directories = { "d:\\maps\\fonts\\", "z:\\fonts\\" };

char const *g_font_cache_directory = g_font_disc_and_cache_directories.cache;
char const *g_font_disc_directory = g_font_disc_and_cache_directories.disc;
/* the language of the font table: NONE until font_table_get_name has looked for the table, 0 for the one
   without a language */
long g_font_active_locale = NONE;

bool fonts_copy_to_utility_drive(void);
char *font_table_get_name(char *buffer, long buffer_size);
char *string_append_suffix(char *string, char const *suffix);
void font_header_load(long font_index, char const *name, bool wait);
void font_cache_initialize(void);
void font_cache_pixels_initialize(void);
void network_session_manager_reset(void);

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

/* Copies the fonts, reads the font table and loads the header of each font file that it names. A file that is
   named twice is loaded once. If the copy fails, the disc error is shown and the map unload is requested that
   main_request_map_change makes. Nothing checks that the table names at most 10 different files, which is all
   that g_font_loading_storage has room for. */
// @retail 0x121fc0
void fonts_initialize(void)
{
	for (long i = 0; i < 11; i++)
		g_font_index_table[i] = -2;
	if (!g_fonts_loaded)
	{
		memset(g_font_loading_storage.entries, 0, k_maximum_font_count * sizeof(s_font_cache_entry));
		if (!fonts_copy_to_utility_drive())
		{
			g_disc_error_active = true;
			main_globals.has_load_error = true;
			g_main_map_unload_requested = true;
			g_main_map_change_pending = true;
			g_main_map_change_request_time = GetTickCount();
			/* State 3 is a running game, state 8 a running match. */
			if (g_session_lifecycle_state.initialized && (g_session_lifecycle_state.state == 3 || g_session_lifecycle_state.state == 8))
				network_session_manager_reset();
		}
		char path[256];
		char table_name[256];
		char text[0x800];
		path[0] = 0;
		font_table_get_name(table_name, sizeof(table_name));
		strncpy(path, g_font_cache_directory, sizeof(path));
		path[255] = 0;
		string_append_suffix(path, table_name);
		bool done;
		bool is_loaded;
		dword volatile text_size;
		async_load_whole_queue_task(path, text, sizeof(text) - 1, 7, 6, &text_size, &is_loaded, &done);
		async_wait_until_done(&done, false);
		if (is_loaded)
		{
			long font_count = 0;
			long file_count = 0;
			char *names[11] = {0};
			text_size = text_size > sizeof(text) - 1 ? sizeof(text) - 1 : text_size;
			text[text_size] = 0;
			char *next;
			char *token = string_next_token(text, "\t\n\r ", &next);
			while (token)
			{
				if (font_count < 11)
				{
					long matching_index = NONE;
					names[font_count] = token;
					for (long previous_index = 0; previous_index < font_count; previous_index++)
					{
						if (!strcmp(token, names[previous_index]))
						{
							matching_index = previous_index;
							break;
						}
					}
					if (matching_index != NONE)
						g_font_index_table[font_count] = g_font_index_table[matching_index];
					else
					{
						g_font_index_table[font_count] = file_count;
						font_header_load(file_count, token, true);
						file_count++;
					}
					font_count++;
				}
				token = string_next_token(next, "\t\n\r ", &next);
			}
		}
		else
		{
			/* Written this way to match the original's code. */
			do {} while (false);
		}
		g_fonts_loaded = true;
	}
	font_cache_initialize();
	font_cache_pixels_initialize();
}
