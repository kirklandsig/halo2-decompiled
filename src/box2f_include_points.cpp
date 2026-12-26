// @flags /O2 /Gr /arch:SSE
/* Grows a box in the plane until it holds a list of points. */

#include "base_definitions.h"
#include "box_points.h"
#include "box2f_include_points.h"

// The result includes the original box as well as the supplied points.
// @retail 0x11f5f0
void box2f_include_points(
	box2f *bounds,
	point2f const *points,
	long count)
{
	long i;

	for (i = 0; i < count; i++)
	{
		box2f_include_point(bounds, points + i);
	}
}
