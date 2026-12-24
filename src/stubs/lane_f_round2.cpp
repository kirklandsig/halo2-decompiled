#include "base_definitions.h"

struct s_bounded_ray;
class c_query_callback;
class c_bounded_query_world
{
public:
	void cast_ray(s_bounded_ray const *ray, c_query_callback *callback);
};

