# Language and text comparison

`language_get_current` calls `get_current_language`, which other callers use inline.
The helper calls `XGetLanguage` only if `g_game_language` holds `NONE` (-1), the empty
cache value. It converts the console setting with `language_from_console_setting` and
caches the result.

`string_compare_ignore_case` reads one plain `char` from each string and passes each to
`towlower`. The input is a narrow string even though the case conversion uses a wide character
routine. Replacing it with a conversion on unsigned bytes can change what reaches that routine
for bytes with the high bit set.

The loop advances the second pointer and reads the first string at a fixed displacement from it.
The first pair that differs after conversion decides the order. If one converted string
is a prefix of the other, the shorter sorts first.
The only results are -1, 0 and 1.

[cached_language.cpp](../../src/menus_and_screens/text/cached_language.cpp) · [language.h](../../include/menus_and_screens/text/language.h) · [string_compare_ignore_case.cpp](../../src/base/string_compare_ignore_case.cpp)
