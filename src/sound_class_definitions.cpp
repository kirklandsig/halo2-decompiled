// @flags /O2 /Ob1 /arch:SSE /Gr
/* a sound class of the sound classes tag, in a file of its own that expands only
   inline-marked functions: retail calls it out of line at every site */

#include "base_definitions.h"
#include "globals.h"
#include "sound_class_definitions.h"

// Returns the sound class definition at the requested index in the sound classes tag.
// @retail 0x221810
s_unknown_5c *sound_class_by_index(
	short index)
{
	return sound_class_definition_get(index);
}
