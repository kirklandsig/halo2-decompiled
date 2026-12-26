/* The world type descriptor uses this callback to collect the objects a world references. */

#ifndef HAVOK_WORLD_REFERENCE_COLLECTION_H
#define HAVOK_WORLD_REFERENCE_COLLECTION_H

struct s_havok_world_reference_source;
struct s_havok_object_pointer_array;

/* Append pointers without taking references. The fixed island must contain at least one body.
   If its first body has no shape, the last fixed body takes its place in the list.
   Active and inactive bodies follow, then query volumes, noncontact constraints, actions and the filter
   if present. */
void __cdecl havok_world_collect_references(
	s_havok_world_reference_source const *owner, s_havok_object_pointer_array *out);

#endif
