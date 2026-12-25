// @flags /O2 /Gr
/* Gives access to an object's node matrices, which are kept inside the object's own data. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_nodes_access.h"

/* The parts of an object read here: the size in bytes and the offset of its node matrices. */
struct s_object_node_block_view
{
	byte unknown000[0x114];
	short node_matrices_size;
	short node_matrices_offset;
};

struct s_object_node_block_header
{
	byte unknown00[8];
	s_object_node_block_view *object;
};

// Returns the first of an object's node matrices and stores how many there are.
// @retail 0xb8c00
transform4x3f *object_nodes_get(long object_index, long *node_count)
{
	s_object_node_block_view *object = ((s_object_node_block_header *)g_object_headers->data)[object_index & 0xffff].object;

	*node_count = object->node_matrices_size / sizeof(transform4x3f);
	return (transform4x3f *)((byte *)object + object->node_matrices_offset);
}
