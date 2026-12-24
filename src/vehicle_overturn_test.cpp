// @flags /O2 /arch:SSE /Gr
/* Players can try to flip an overturned vehicle upright instead of entering it. Scripts can also
   test whether the vehicle is overturned. */

#include "base_definitions.h"
#include "globals.h"
#include <math.h>

struct s_vehicle_tilt_view
{
	byte unknown00[0x84];
	real up_z;
};

struct s_vehicle_tilt_header
{
	byte unknown00[8];
	s_vehicle_tilt_view *object;
};

/* The threshold angle is in radians. */
struct s_vehicle_flip_settings
{
	byte unknown00[0x70];
	real angle;
};

struct s_vehicle_flip_globals
{
	byte unknown00[0xf4];
	s_vehicle_flip_settings *settings;
};

// Returns true when the vehicle's up axis falls below the configured angle above the horizontal.
__declspec(noinline)
// @retail 0xf5dc0
bool vehicle_is_overturned(long object_index)
{
	s_vehicle_tilt_view *object = ((s_vehicle_tilt_header *)g_object_headers->data)[object_index & 0xffff].object;

	if (object->up_z < cos(1.5707964f - ((s_vehicle_flip_globals *)g_globals_tag)->settings->angle))
		return true;
	return false;
}
