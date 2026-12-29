// @flags /O2 /Gr
/* Gives access to an object's node matrices, which are kept inside the object's own data. */

#include "base_definitions.h"
#include "globals.h"
#include "object_datum.h"
#include "real_math_types.h"
#include "object_nodes_access.h"

// Returns the first of an object's node matrices and stores how many there are.
// @retail 0xb8c00
transform4x3f *object_nodes_get(long object_index, long *node_count)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

	*node_count = object->node_matrices_size / sizeof(transform4x3f);
	return (transform4x3f *)((byte *)object + object->node_matrices_offset);
}
