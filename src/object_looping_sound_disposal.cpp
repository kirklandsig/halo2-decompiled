// @flags /O2 /Gr
/* The shut down step of the looping sounds that objects, effects, impacts and scripts play. */

#include "base_definitions.h"
#include "globals.h"

// @retail 0x188850
void object_looping_sounds_dispose(void)
{
	if (g_object_looping_sounds)
	{
		g_object_looping_sounds = 0;
	}
}
