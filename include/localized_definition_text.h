/* The level menu reads campaign names and descriptions and multiplayer map names in the current language. Each
   lookup returns the text stored in the level entry. Portuguese and unrecognized console settings select English. */

#ifndef LOCALIZED_DEFINITION_TEXT_H
#define LOCALIZED_DEFINITION_TEXT_H

#include <stddef.h>

struct s_campaign_level_entry;
struct s_multiplayer_level_entry;

wchar_t *__fastcall level_get_campaign_name(s_campaign_level_entry *level);
wchar_t *__fastcall level_get_campaign_description(s_campaign_level_entry *level);
wchar_t *__fastcall level_get_multiplayer_name(s_multiplayer_level_entry *level);

#endif
