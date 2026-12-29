/* The type descriptor identifies the deactivator that rejects both sleep tests. */

#ifndef PHYSLIB_SHARED_DEACTIVATOR_DESCRIPTOR_H
#define PHYSLIB_SHARED_DEACTIVATOR_DESCRIPTOR_H

#include "physlib_type_descriptor_storage.h"

extern unsigned char g_physlib_shared_deactivator_type[k_physlib_type_descriptor_size];

/* Return the descriptor registered for the shared deactivator. */
void *__cdecl physlib_shared_deactivator_get_class();

#endif
