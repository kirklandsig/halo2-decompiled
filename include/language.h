/* The game uses the console language to select localized text. The first lookup replaces
   NONE in g_game_language with the game's language index. */

#ifndef LANGUAGE_H
#define LANGUAGE_H

#include "base_definitions.h"
#include "languages.h"
#include <xtl.h>

extern long g_game_language;

/* Console settings 1 through 8 select game languages 0 through 7 in order.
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

#endif
