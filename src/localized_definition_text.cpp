// @flags /O2 /Gr
/* The names and descriptions of levels in the current language. A definition has room for nine languages, of which the
   last is never the current one. */

#include "base_definitions.h"
#include <xtl.h>
#include "language.h"
#include "localized_definition_text.h"
#include "level_definitions.h"

// @retail 0x2afd10
wchar_t *level_get_campaign_name(s_campaign_level_entry *level)
{
	return level->names[get_current_language()];
}

// @retail 0x2afd40
wchar_t *level_get_campaign_description(s_campaign_level_entry *level)
{
	return level->descriptions[get_current_language()];
}

// @retail 0x2afd70
wchar_t *level_get_multiplayer_name(s_multiplayer_level_entry *level)
{
	return level->names[get_current_language()];
}
