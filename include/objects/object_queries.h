/* Finding a live object, following its parents and reading its location, motion, nodes, regions and tints. */

#ifndef OBJECT_QUERIES_H
#define OBJECT_QUERIES_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_object;

/* Records where the object lies in a section of the level. The section's binary space partition
   (BSP) tree divides space into leaves. A cluster groups leaves into a region of the level.
   The leaf and cluster can each be NONE outside the map. */
struct s_location
{
	long leaf_index;
	short cluster_index;
	short bsp_index;  /* position queries retain the loaded BSP even when the point is outside it */
};

/* Returns the world transform of a node, as a pointer into the live node array. The caller supplies
   a valid node index. */
transform4x3f *object_node_transform(long object_index, short node_index);

/* Returns true if this object or any ancestor is hidden or pending deletion. */
bool object_or_parent_hidden(long object_index);

/* Copies the topmost parent's location into location and returns that pointer. */
s_location *object_get_root_location(long object_index, s_location *location);

/* Writes the root object's linear and angular velocities. With a usable main rigid body, reads
   its velocities or writes zero vectors if the root is at rest. Without one, uses the root's
   stored velocities even at rest. Either output may be NULL. */
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);

/* Writes the number of model regions and the addresses of three arrays inside the live object, with one
   entry per region. A region is a model part. A permutation is one version of that part.
   The first two arrays hold one byte per region for the current permutation and the one saved at creation.
   The last holds one s_region_permutation_choice per region.
   The arrays move with the object when it grows or garbage collection compacts memory.
   region_count is required. Each array output may be NULL. saved_permutations and choices receive
   addresses as longs. */
void __fastcall object_get_region_arrays(long object_index, long *region_count, byte **current_permutations,
	long *saved_permutations, long *choices);

/* Copies the current RGB tint and returns true if the tint index is valid.
   An invalid index returns false and leaves the output untouched. */
bool __fastcall object_get_tint_color(long object_index, long tint_index, point3f *color);

/* Returns the live object if its index is valid and its type is in the mask.
   Returns NULL for a stale or missing index or an excluded type. A mask of NONE accepts all types,
   and zero accepts none. s_object is a partial view of s_object_common_datum, shared through object_regions.h. */
s_object *__fastcall object_try_get(long object_index, dword type_mask);

/* Gives the same result as object_try_get. The extra lower bound test always passes because the
   slot is the low 16 bits of the object index. */
s_object *__fastcall object_try_get_bounded(long object_index, dword type_mask);

/* Returns the index of the first object whose is_variant_child bit is clear. Starts with the object
   itself and follows parent links past children created by their parent's model variant.
   Returns NONE if the chain runs out or the input is NONE. */
long __fastcall object_get_controlling_parent(long object_index);

/* Returns the topmost parent, the object itself if unattached, or NONE for NONE. */
long __fastcall object_get_root(long object_index);

#endif
