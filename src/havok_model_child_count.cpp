// @flags /O2 /GL-
// Havok (third-party physics library): a field accessor.

#include "shape_child_list.h"

// @retail 0x2fc1a0
long c_physics_model_shape_list::child_count()
{
    return shape_count;
}
