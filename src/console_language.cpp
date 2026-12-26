// @flags /O2 /Gr
/* The console's settings as the game reads them: its language as one of the game's own, the letters that stand for a
   language in the names of files, and the region of the world. */

#include "base_definitions.h"
#include <stdarg.h>
#include <xtl.h>
#include "language.h"

enum
{
	_console_language_english = 1,
	_console_language_japanese = 2,
	_console_language_german = 3,
	_console_language_french = 4,
	_console_language_spanish = 5,
	_console_language_italian = 6,
	_console_language_korean = 7,
	_console_language_chinese = 8,
	_console_language_portuguese = 9
};

// Turns the console's language setting into a value of e_language (language.h). Portuguese and unknown
// settings give English.
// @retail 0x11ca80
long language_from_console_setting(long console_language)
{
	switch (console_language)
	{
	case _console_language_english:
		return _language_english;
	case _console_language_japanese:
		return _language_japanese;
	case _console_language_german:
		return _language_german;
	case _console_language_french:
		return _language_french;
	case _console_language_spanish:
		return _language_spanish;
	case _console_language_italian:
		return _language_italian;
	case _console_language_korean:
		return _language_korean;
	case _console_language_chinese:
		return _language_chinese;
	case _console_language_portuguese:
		return _language_english;
	default:
		return _language_english;
	}
}

enum e_console_region
{
	_console_region_north_america = 0,
	_console_region_japan = 1,
	_console_region_rest_of_world = 2,
	_console_region_manufacturing = 3
};

/* The cached region is NONE until the first query. */
long g_console_cached_region = NONE;

// Returns the language code used in file names. English and unknown language numbers give an empty string.
// @retail 0x11cb00
char const *language_get_code(
	long language)
{
	struct
	{
		long language;
		char const *name;
	} const names[k_language_count] =
	{
		{ _language_english, "" },
		{ _language_japanese, "jpn" },
		{ _language_german, "de" },
		{ _language_french, "fr" },
		{ _language_spanish, "sp" },
		{ _language_italian, "it" },
		{ _language_korean, "kor" },
		{ _language_chinese, "cht" },
		{ _language_portuguese, "pt" }
	};
	char const *name = "";
	dword i = 0;

	do
	{
		if (names[i].language == language)
		{
			name = names[i].name;
			break;
		}
		i++;
	}
	while (i < k_language_count);
	return name;
}

// Returns the game's region number for the console. The first call saves it for later calls.
// North America is 0, Japan is 1, the rest of the world is 2 and manufacturing is 3.
// An unknown region counts as North America.
// @retail 0x11cbb0
long console_get_region()
{
	if (g_console_cached_region == NONE)
	{
		long region = _console_region_north_america;

		switch (XGetGameRegion())
		{
		case XC_GAME_REGION_NA:
			region = _console_region_north_america;
			break;
		case XC_GAME_REGION_JAPAN:
			region = _console_region_japan;
			break;
		case XC_GAME_REGION_RESTOFWORLD:
			region = _console_region_rest_of_world;
			break;
		case XC_GAME_REGION_MANUFACTURING:
			region = _console_region_manufacturing;
			break;
		}
		g_console_cached_region = region;
	}
	return g_console_cached_region;
}
