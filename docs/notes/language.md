# Language and text comparison

`language_get_current` uses the same `get_current_language` helper as inline callers. Only
`NONE` in `g_game_language` triggers a call to `XGetLanguage`. The game converts the console
setting with `language_from_console_setting` and caches the result.

`string_compare_ignore_case` reads one plain `char` from each string and passes each to
`towlower`. The input is a narrow string even though the case conversion uses a wide character
routine. Replacing it with a conversion on unsigned bytes can change what reaches that routine
for bytes with the high bit set.

The loop advances the second pointer and reads the first string at a fixed displacement from it.
The first unequal pair decides the order. If one string is a prefix, the shorter sorts first.
The only results are -1, 0 and 1.

[cached_language.cpp](../../src/cached_language.cpp) · [language.h](../../include/language.h) · [string_compare_ignore_case.cpp](../../src/string_compare_ignore_case.cpp)
