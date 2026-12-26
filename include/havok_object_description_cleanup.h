/* Physics object descriptions can own an array of body properties. */

#ifndef HAVOK_OBJECT_DESCRIPTION_CLEANUP_H
#define HAVOK_OBJECT_DESCRIPTION_CLEANUP_H

struct s_havok_body_property_storage;

/* Free owned property storage. The array pointer, count and capacity stay unchanged. */
void __cdecl havok_description_release_properties(s_havok_body_property_storage *description);

#endif
