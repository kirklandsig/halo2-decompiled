/* The game reads the console's language and region and uses language codes in file names.
   The language selects localized text. The first lookup replaces NONE in g_game_language
   with the game's language index. */

#ifndef LANGUAGE_H
#define LANGUAGE_H

#include "base_definitions.h"
#include "languages.h"
#include <xtl.h>

extern long g_game_language;

/* Returns the game's language index for a console language setting.
   Settings 1 through 8 select game languages 0 through 7 in order.
   Portuguese (9) and unknown settings give English. */
long language_from_console_setting(long console_language);

inline long get_current_language(void)
{
	if (g_game_language == NONE)
	{
		g_game_language = language_from_console_setting(XGetLanguage());
	}
	return g_game_language;
}

/* Returns the language code used in file names, or an empty string for English or an unknown language. */
char const *__fastcall language_get_code(long language);

/* Returns the game's region number for the console. The first call saves it for later calls.
   North America is 0, Japan is 1, the rest of the world is 2 and manufacturing is 3.
   An unknown region counts as 0. */
long __fastcall console_get_region();

#endif
