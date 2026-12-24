// @flags /O2 /Gr
/* BINK_INITIALIZATION.CPP: a lifecycle callback (entry 11, initialize): registers the Bink memory callbacks */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>

void *__stdcall bink_memory_allocate(unsigned long size);
void __stdcall bink_memory_free(void *block);
int __stdcall BinkSetMemory(void *(__stdcall *allocate)(unsigned long), void (__stdcall *free)(void *));

// Clears playback state, installs the allocation and free callbacks and enables movie playback.
// @retail 0x155ea0
void bink_playback_register_memory_callbacks(void)
{
	memset(&g_4e9188, 0, sizeof(g_4e9188));
	BinkSetMemory(bink_memory_allocate, bink_memory_free);
	g_4e9188.initialized = true;
}
