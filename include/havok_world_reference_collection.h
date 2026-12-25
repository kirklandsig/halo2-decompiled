/* The world type descriptor uses this callback to collect the objects a world references. */

#ifndef HAVOK_WORLD_REFERENCE_COLLECTION_H
#define HAVOK_WORLD_REFERENCE_COLLECTION_H

struct s_havok_world_reference_source;
struct s_havok_object_pointer_array;

/* The caller keeps any entries already in the list. Bodies come first, then query volumes, noncontact
   constraints, actions and the world's collision filter, if present. */
void __cdecl havok_world_collect_references(
	s_havok_world_reference_source const *owner, s_havok_object_pointer_array *out);

#endif
