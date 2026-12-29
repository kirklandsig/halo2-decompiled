/* The game's language indices select text and menu sounds. See language.h for the current language. */

#ifndef LANGUAGES_H
#define LANGUAGES_H

/* Portuguese has a language code and a menu sound entry. A console set to Portuguese selects English,
   and saved game names use the English text for Portuguese. */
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
