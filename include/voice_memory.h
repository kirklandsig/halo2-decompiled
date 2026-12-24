/* VOICE_MEMORY.H: the physical memory allocation used by the init callbacks
   of the table at 0x453c00  */

#ifndef VOICE_MEMORY_H
#define VOICE_MEMORY_H

#include <xtl.h>
#include "physical_memory_stages.h"

/* allocates size bytes from the top of the current physical memory stage
   into result (0 when the stage is full) */
#define PHYSICAL_MEMORY_ALLOCATE(result, size) \
	((result) = (long)physical_memory_malloc_fixed((size), PAGE_READWRITE))

#endif