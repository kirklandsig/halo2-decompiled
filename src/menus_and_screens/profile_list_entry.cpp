// @flags /O1 /Oi /Gr /GL-
/* An empty cache entry for either profile list. The constructor clears the settings and leaves
   display_name for profile_list_get_display_name to fill when it appends a gamertag. */
#include "base_definitions.h"
#include "profile_select_screen.h"
#include <string.h>

// @retail 0x18f35e
s_profile_list_entry::s_profile_list_entry()
{
	profile_index = NONE;
	memset(&settings, 0, sizeof(settings));
}
