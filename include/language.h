/* The game uses the console language to select localized text. The first lookup replaces
   NONE in g_game_language with the game's language index. */

#ifndef LANGUAGE_H
#define LANGUAGE_H

#include "base_definitions.h"
#include <xtl.h>

extern long g_game_language;

/* Saved game names and the menus' sounds also have an entry for the last one. It uses English text, and no console
   setting selects it. */
enum e_language
{
	_language_english,
	_language_japanese,
	_language_german,
	_language_french,
	_language_spanish,
	_language_italian,
	_language_korean,
	_language_chinese,
	k_language_other
};

/* Console settings 1 through 8 map to indices 0 through 7. Portuguese and unknown settings use English. */
long language_from_console_setting(long value);

inline long get_current_language(void)
{
	if (g_game_language == NONE)
	{
		g_game_language = language_from_console_setting(XGetLanguage());
	}
	return g_game_language;
}

#endif
