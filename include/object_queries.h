/* Questions about an object: the matrix of a node, whether it is hidden, where it is, how fast it moves. */
#ifndef OBJECT_QUERIES_H
#define OBJECT_QUERIES_H

#include "base_definitions.h"
#include "real_math_types.h"

/* Where an object is in the level: its leaf and cluster, and the structure bsp they belong to. */
struct s_location
{
	long leaf_index;
	short cluster_index;
	short bsp_index;
};

transform4x3f *object_node_transform(long object_index, short node_index);
bool object_or_parent_hidden(long object_index);
s_location *object_get_root_location(long object_index, s_location *location);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);

struct s_object;

/* Each array is optional. The saved permutations are the original choices made at creation.
   The last array records the current permutation choice, damage state, flags and effect. */
void __fastcall object_get_region_arrays(long object_index, long *region_count, byte **current_permutations,
	long *saved_permutations, long *choices);

/* Reads one of an object's current tint colors. Returns false when it has no such color.
   At change_colors_offset the object holds its base colors followed by as many current ones. */
bool __fastcall object_get_tint_color(long object_index, long index, point3f *out);

/* Returns an object if its index is still valid and its type is in the mask, or NULL. */
s_object *__fastcall object_try_get(long object_index, dword type_mask);

/* Works like object_try_get. Masking the index to 16 bits makes the extra index >= 0 test always true. */
s_object *__fastcall object_try_get_bounded(long object_index, dword type_mask);

/* Climbs from an object to its parent as long as the object is one that the parent's model variant
   created, and returns the object where that ends. */
long __fastcall object_get_controlling_parent(long object_index);

/* Returns the topmost parent of an object. */
long __fastcall object_get_root(long object_index);

#endif
