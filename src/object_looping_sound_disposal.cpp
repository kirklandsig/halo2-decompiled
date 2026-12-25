// @flags /O2 /Gr
/* Shutdown clears the pointer to the looping sound pool shared by objects, effects, impacts and scripts. */

#include "base_definitions.h"
#include "globals.h"
#include "object_looping_sound_disposal.h"

// @retail 0x188850
void object_looping_sounds_dispose(void)
{
	if (g_object_looping_sounds)
	{
		g_object_looping_sounds = 0;
	}
}
