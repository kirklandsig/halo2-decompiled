/* The type descriptor identifies the deactivator that rejects both sleep tests. */

#ifndef HAVOK_SHARED_DEACTIVATOR_DESCRIPTOR_H
#define HAVOK_SHARED_DEACTIVATOR_DESCRIPTOR_H

enum { k_havok_type_descriptor_size = 40 };

extern unsigned char g_havok_shared_deactivator_type[k_havok_type_descriptor_size];

/* Return the descriptor registered for the shared deactivator. */
void *__cdecl havok_shared_deactivator_get_class();

#endif
