/* Gives the console's language and region in the game's own numbers. The language selects the localized text, and its
   code is part of file names. get_current_language is the usual way to ask for it. */

#ifndef LANGUAGE_H
#define LANGUAGE_H

#include "base_definitions.h"
#include "languages.h"
#include <xtl.h>

/* The game's current language (e_language), or NONE until the first lookup. */
extern long g_game_language;

/* The console's region in the game's own numbers. The console's library uses others (XC_GAME_REGION_...). */
enum e_console_region
{
	_console_region_north_america = 0,
	_console_region_japan = 1,
	_console_region_rest_of_world = 2,
	_console_region_manufacturing = 3
};

/* Returns the game's language index (e_language in languages.h) for a console language setting.
   Settings 1 through 8 select _language_english (0) through _language_chinese (7) in order.
   Portuguese (9) and unknown settings give English. */
long language_from_console_setting(long console_language);

/* Returns the current language (e_language). It reads the console's setting if g_game_language is NONE.
   language_get_current in cached_language.h does the same as an ordinary function. */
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

/* Returns the console's region as an e_console_region. The first call saves it for later calls.
   An unknown region counts as North America. */
long __fastcall console_get_region();

#endif
