#include "base_definitions.h"

struct s_session_search;


// c_havok_shape_collection_base inherits c_a name virtuals.
struct s_havok_shape_ray;
struct s_havok_ray_context;
class c_collision_instance_query;
struct c_shape_library_base_a
{
    void havok_tree_shape_collect_hits(s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback);
};
