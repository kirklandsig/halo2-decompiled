// @flags /O2 /Ob1 /arch:SSE /Gr
/* Looks up the settings shared by sounds of one class in the sound classes tag named by g_globals_tag. It has a file
   of its own so that it is called and not inlined, to match the original's code. The inline lookup is in
   sound_class_definitions.h. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_class_definitions.h"

// @retail 0x221810
s_sound_class_settings *sound_class_by_index(
	short index)
{
	return sound_class_definition_get(index);
}
