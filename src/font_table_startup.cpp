// @flags /O2 /arch:SSE /Gr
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
long g_font_active_locale = NONE;
bool fonts_copy_to_utility_drive(void);
char *font_table_get_name(char *arg_0, long arg_1);
char *string_append_suffix(char *arg_0, char const *arg_1);
void font_header_load(long arg_0, char const *arg_1, bool arg_2);
void font_cache_initialize(void);
void font_cache_pixels_initialize(void);
void network_session_manager_reset(void);

/* the next token of a string separated by any of the delimiters (NULL when
   there is none); the token is terminated in place and *next set to the text
   after it */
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

/* loads the font table file named by the build's text path and maps its tokens to font files; the read
   runs on the async thread, which writes the size while this thread waits, and the failed read's else
   arm holds only a statement the release build compiles out */
// @retail 0x121fc0
void fonts_initialize(void)
{
	for (long local_0 = 0; local_0 < 11; local_0++)
		g_font_index_table[local_0] = -2;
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
			if (g_session_lifecycle_state.initialized && (g_session_lifecycle_state.state == 3 || g_session_lifecycle_state.state == 8))
				network_session_manager_reset();
		}
		char local_3[256];
		char local_4[256];
		char local_5[0x800];
		local_3[0] = 0;
		font_table_get_name(local_4, sizeof(local_4));
		strncpy(local_3, g_font_cache_directory, sizeof(local_3));
		local_3[255] = 0;
		string_append_suffix(local_3, local_4);
		bool local_6;
		bool local_7;
		dword volatile local_8;
		async_load_whole_queue_task(local_3, local_5, sizeof(local_5) - 1, 7, 6, &local_8, &local_7, &local_6);
		async_wait_until_done(&local_6, false);
		if (local_7)
		{
			long local_10 = 0;
			long local_11 = 0;
			char *local_9[11] = {0};
			local_8 = local_8 > sizeof(local_5) - 1 ? sizeof(local_5) - 1 : local_8;
			local_5[local_8] = 0;
			char *local_12;
			char *local_13 = string_next_token(local_5, "\t\n\r ", &local_12);
			while (local_13)
			{
				if (local_10 < 11)
				{
					long local_14 = NONE;
					local_9[local_10] = local_13;
					for (long local_15 = 0; local_15 < local_10; local_15++)
					{
						if (!strcmp(local_13, local_9[local_15]))
						{
							local_14 = local_15;
							break;
						}
					}
					if (local_14 != NONE)
						g_font_index_table[local_10] = g_font_index_table[local_14];
					else
					{
						g_font_index_table[local_10] = local_11;
						font_header_load(local_11, local_13, true);
						local_11++;
					}
					local_10++;
				}
				local_13 = string_next_token(local_12, "\t\n\r ", &local_12);
			}
		}
		else
		{
			do {} while (false);
		}
		g_fonts_loaded = true;
	}
	font_cache_initialize();
	font_cache_pixels_initialize();
}
