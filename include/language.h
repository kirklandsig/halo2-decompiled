#ifndef LANGUAGE_H
#define LANGUAGE_H

#include "base_definitions.h"
#include <xtl.h>

/* the language the game's text is in, NONE until first asked (g_game_language,
   globals.cpp); string_format_and_virtual_memory.cpp converts XGetLanguage's value */
extern long g_game_language;

/* the game's languages: language_from_console_setting maps XGetLanguage's XC_LANGUAGE_*
   values onto these (Portuguese and unknown values become English). The
   localized tables in src/saved_game_storage.cpp also have an entry for 8,
   which nothing maps to; it gets the English text. */
enum e_language
{
	_language_english,
	_language_japanese,
	_language_german,
	_language_french,
	_language_spanish,
	_language_italian,
	_language_korean,
	_language_chinese
};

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
