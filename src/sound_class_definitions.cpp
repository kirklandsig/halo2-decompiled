// @flags /O2 /Ob1 /arch:SSE /Gr
/* The lookup of a sound class. It has a file of its own so that it is called and not inlined, to match the
   original's code. */

#include "base_definitions.h"
#include "globals.h"
#include "sound_class_definitions.h"

// @retail 0x221810
s_sound_class_settings *sound_class_by_index(
	short index)
{
	return sound_class_definition_get(index);
}
