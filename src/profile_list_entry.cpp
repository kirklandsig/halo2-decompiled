// @flags /O1 /Oi /Gr /GL-
/* The empty entry of a profile list: no profile and cleared settings. It has a file of its own to match the
   original's code, which calls it with the standard convention when it builds the four entries of
   c_profile_mode_list. */
#include "base_definitions.h"
#include "screen_widgets.h"
#include "profile_select_screen.h"
#include <string.h>
#include "record_pool.h"

// @retail 0x18f35e
s_profile_list_entry::s_profile_list_entry()
{
	profile_index = NONE;
	memset(&settings, 0, sizeof(settings));
}
