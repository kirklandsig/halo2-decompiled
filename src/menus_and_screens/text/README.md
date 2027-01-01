# Fonts, languages and the layout of text

Menus, the display during play, subtitles and the scoreboard all draw their words with the code in this folder. It answers four
questions: which language, which words, which letters and where each letter goes. A font file stores each letter as a small compressed
picture with its measurements. The game can load letters before it needs them. The string tables in a map file hold UTF-8 text.
The game copies a translation into a wide string of 16-bit values for display.

## How it works

1. **The language.** [`language_get_current`](cached_language.cpp) asks the console once and remembers the answer.
   [`language_from_console_setting`](console_language.cpp) turns the setting into one of the game's languages, with English for
   Portuguese and for anything unknown.
2. **The words.** [`string_table_load`](localized_string_tables.cpp) loads one language's table from the map file.
   Each string list covers a range of that table. Give [`localized_text_copy`](localized_string_tables.cpp) a list and a numeric
   string identifier to look up a translation. For prompts, [`hud_get_message_text`](../hud/new_hud_state_and_layouts.cpp) supplies the HUD list.
3. **Live values.** A text can hold special characters that stand for a player's name, the time left or the button for an action.
   [`parse_text_substitutions`](user_interface_text_parser.cpp) replaces them and turns typed faces into icons. The pictures of buttons
   are letters of the font.
4. **The fonts.** At startup, [`fonts_initialize`](font_table_startup.cpp) copies the fonts from the disc to the hard disk if needed.
   A text file, the font table, names the font of each text style.
5. **The letters.** Before drawing a string, a menu calls [`text_string_is_ready`](text_layout.cpp). It checks up to 2047 decoded
   characters and requests missing letters through [`font_cache_predict_character`](font_character_loading.cpp).
   If the font has no header, `text_string_is_ready` returns true without checking any letters.
   The menu skips the string if the check returns false. The reads run in the background. Each frame [`font_cache_update`](font_character_loading.cpp)
   retries the requests on its list. A full list leaves new requests out. Letters not used for a while make room for new ones.
6. **The layout.** [`text_layout_lines`](text_layout.cpp) breaks the text into lines and columns, aligns each line and calls a function
   for each visible letter. One such function draws and another measures.
7. **Drawing.** [`text_draw_string`](../../rendering/render_device.cpp) calls `text_convert_escapes` and then
   `text_draw_characters`. The layout calls `text_draw_with_shadow` for each visible letter.
   `font_render_cache_add_character` puts the letter's picture from the [font file](font_loading.cpp) in a shared bitmap.

## Where to start

- [text_layout.cpp](text_layout.cpp) shows how a style is set, where a line breaks and how to measure a string.
- In [user_interface_text_parser.cpp](user_interface_text_parser.cpp), `g_ui_text_substitutions_table` lists the special characters
  for icons and live values. For commands beginning with `|`, see `unicode_string_to_characters` in [text_layout.cpp](text_layout.cpp).
- [font_character_loading.cpp](font_character_loading.cpp) shows the way of one letter from the font file to memory.
- [localized_string_tables.cpp](localized_string_tables.cpp) shows how a text is found by its identifier.
- The widgets that hold texts are in [menus_and_screens](../README.md) and [menus_and_screens/hud](../hud/README.md). Plain string functions, such as copying and formatting, are in [base](../../base/README.md).
- The note on [language and text comparison](../../../docs/notes/language.md) tells how names are compared.

## The files

### Languages and words

| File | What it holds |
| --- | --- |
| [cached_language.cpp](cached_language.cpp) [.h](../../../include/menus_and_screens/text/cached_language.h) | Returns the cached text language or reads the console setting on first use |
| [console_language.cpp](console_language.cpp) | Turns the console's settings into a language, its code in file names and a region of the world |
| [localized_string_tables.cpp](localized_string_tables.cpp) [.h](../../../include/menus_and_screens/text/localized_string_tables.h) | Loads language tables from the map file and finds texts in them |
| [localized_definition_text.cpp](localized_definition_text.cpp) [.h](../../../include/menus_and_screens/text/localized_definition_text.h) | Selects level names and campaign descriptions in the current language |
| [user_interface_text_parser.cpp](user_interface_text_parser.cpp) [.h](../../../include/menus_and_screens/text/user_interface_text_parser.h) | Replaces menu and HUD text codes with live values, control pictures and emoticons |

### Fonts and layout

| File | What it holds |
| --- | --- |
| [font_table_startup.cpp](font_table_startup.cpp) [.h](../../../include/menus_and_screens/text/font_table_startup.h) | Maps text styles to files, loads each distinct font header and starts character caches |
| [font_loading.cpp](font_loading.cpp) [.h](../../../include/menus_and_screens/text/font_loading.h) | Copies localized fonts, reads headers, calculates text spacing and decodes character images |
| [font_character_loading.cpp](font_character_loading.cpp) [.h](../../../include/menus_and_screens/text/font_character_loading.h) | Loads character measurements and pixels on demand, preloads predicted characters and evicts old ones |
| [text_layout.cpp](text_layout.cpp) [.h](../../../include/menus_and_screens/text/text_layout.h) | Styles, wraps, aligns and measures text and requests missing characters |

### Records and declarations

| File | What it holds |
| --- | --- |
| [languages.h](../../../include/menus_and_screens/text/languages.h) | Language codes for localized text and menu sounds |
| [language.h](../../../include/menus_and_screens/text/language.h) | Calls to select and remember the game language from console settings |
| [localized_string_table_records.h](../../../include/menus_and_screens/text/localized_string_table_records.h) | Table of one language's texts in the map file and the references that find them |
| [text_style_clear.h](../../../include/menus_and_screens/text/text_style_clear.h) | Restores the default font, color and alignment and clears shadows and tab stops |
| [font_loading_storage.h](../../../include/menus_and_screens/text/font_loading_storage.h) | Storage for open font files, their headers and pending reads |
| [font_cache_characters.h](../../../include/menus_and_screens/text/font_cache_characters.h) | Cached character records for measurements, loading progress, compressed pixels and bitmap slots |
| [font_prediction_argument.h](../../../include/menus_and_screens/text/font_prediction_argument.h) | Argument carrying a font slot or character code for preloading |
| [font_render_cache.h](../../../include/menus_and_screens/text/font_render_cache.h) | Record linking a cached character to its position in the font bitmap |
| [glyph_cache.h](../../../include/menus_and_screens/text/glyph_cache.h) | Font cache records for characters and their positions in a shared bitmap |
