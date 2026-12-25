/* Campaign levels and multiplayer maps store their text in eight languages. */

#ifndef LOCALIZED_DEFINITION_TEXT_H
#define LOCALIZED_DEFINITION_TEXT_H

#include <stddef.h>

struct s_localized_name;
struct s_localized_description;
struct s_localized_short_name;

wchar_t *__fastcall localized_name_get(s_localized_name *definition);
wchar_t *__fastcall localized_description_get(s_localized_description *definition);
wchar_t *__fastcall localized_short_name_get(s_localized_short_name *definition);

#endif
