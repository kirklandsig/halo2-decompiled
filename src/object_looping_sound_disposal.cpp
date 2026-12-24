// @flags /O2 /Gr
/* OBJECT_LOOPING_SOUND_DISPOSAL.CPP: an object looping sounds lifecycle callback (entry 46, dispose) */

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
