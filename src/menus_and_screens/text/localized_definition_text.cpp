// @flags /O2 /Gr
// The interface reads campaign level names and descriptions and multiplayer map names
// from their definitions in the current language. Portuguese and unrecognized console
// settings select the English text.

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
