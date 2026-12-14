#include "unknown_11c920.h"

/* Values assigned by retail startup initializers 377670, 377690, 3776b0, 3776d0: the default
   field of view (70 degrees), its range (1 to 110 degrees) and the largest scale. */
real g_54e854;
real g_54e858;
real g_54e85c;
real g_54e860;

struct c_view_limits_initializer
{
	c_view_limits_initializer()
	{
		g_54e854 = 1.22173047f;
		g_54e858 = 0.0174532924f;
		g_54e85c = 1.91986215f;
		g_54e860 = 50000.0f;
	}
};

static c_view_limits_initializer initialize_view_limits;
