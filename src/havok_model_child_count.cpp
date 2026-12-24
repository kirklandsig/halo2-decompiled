// @flags /O2 /GL-
// Physics queries use the shape count to enumerate the children of a model shape list.

#include "shape_child_list.h"

// @retail 0x2fc1a0
long c_physics_model_shape_list::child_count()
{
    return shape_count;
}
