/* Physics object descriptions can own an array of body properties. */

#ifndef HAVOK_OBJECT_DESCRIPTION_CLEANUP_H
#define HAVOK_OBJECT_DESCRIPTION_CLEANUP_H

struct s_havok_body_property_storage;

/* The description frees the property array only if it owns the storage. */
void __cdecl havok_description_release_properties(s_havok_body_property_storage *description);

#endif
