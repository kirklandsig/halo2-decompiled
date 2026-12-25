/* Physics descriptions and transform query volumes release their storage here. */

#ifndef HAVOK_OBJECT_DESCRIPTION_CLEANUP_H
#define HAVOK_OBJECT_DESCRIPTION_CLEANUP_H

struct s_havok_body_property_storage;

/* The description frees the property array only if it owns the storage. */
void __cdecl havok_description_release_properties(s_havok_body_property_storage *object);

#endif
