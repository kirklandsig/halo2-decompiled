// @flags /O2 /Gr /GL-
// Destroying a convex hull releases its vertex blocks and plane storage through the array destructors.
#include "allocated_hull_shape.h"

// @retail 0x1eb410 deleting c_shape_arrays

// @retail 0x1eb440 destructor c_shape_arrays

