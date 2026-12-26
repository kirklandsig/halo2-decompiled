/* The languages of the game's texts. Wherever there is a text for each language, its number (e_language) finds
   the text. language.h has the language in use. */

#ifndef LANGUAGES_H
#define LANGUAGES_H

/* Portuguese has no texts of its own: the English ones stand in its place, and the console's setting for it gives
   English (language_from_console_setting). Only the letter codes and the menus' sounds know it. */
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
	_language_portuguese,

	k_language_count
};

#endif
