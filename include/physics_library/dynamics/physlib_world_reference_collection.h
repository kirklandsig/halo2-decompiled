/* The world type descriptor uses this callback to collect the objects a world references. */

#ifndef PHYSLIB_WORLD_REFERENCE_COLLECTION_H
#define PHYSLIB_WORLD_REFERENCE_COLLECTION_H

struct s_physlib_world_reference_source;
struct s_physlib_object_pointer_array;

/* Appends pointers to the objects the world references without taking references. An island is a group of
   bodies that the world simulates together, and the fixed island holds immovable bodies. The fixed island
   must contain at least one body. If its first body has no shape, the list drops it and fills the gap from
   the end of the fixed bodies. Active and inactive bodies follow, then query volumes (regions that track
   overlapping bodies), noncontact constraints, actions (objects an island calls each step) and the filter
   if present. */
void __cdecl physlib_world_collect_references(
	s_physlib_world_reference_source const *owner, s_physlib_object_pointer_array *out);

#endif
