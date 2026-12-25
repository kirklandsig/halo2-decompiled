// @flags /O2 /Gr
/* Campaign levels and multiplayer maps store their text in eight languages.
   These lookups return pointers into the definition for the current language. */

#include "base_definitions.h"
#include <xtl.h>
#include "language.h"
#include "localized_definition_text.h"

enum
{
	k_language_count = 8
};

struct s_localized_name
{
	byte unknown00[0x10];
	wchar_t names[k_language_count][0x20];
};

struct s_localized_description
{
	byte unknown000[0x250];
	wchar_t descriptions[k_language_count][0x80];
};

struct s_localized_short_name
{
	byte unknown00[0xc];
	wchar_t names[k_language_count][0x20];
};

// @retail 0x2afd10
wchar_t *localized_name_get(s_localized_name *definition)
{
	return definition->names[get_current_language()];
}

// @retail 0x2afd40
wchar_t *localized_description_get(s_localized_description *definition)
{
	return definition->descriptions[get_current_language()];
}

// @retail 0x2afd70
wchar_t *localized_short_name_get(s_localized_short_name *definition)
{
	return definition->names[get_current_language()];
}
