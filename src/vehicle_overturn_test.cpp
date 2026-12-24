// @flags /O2 /arch:SSE /Gr
/* The test for a vehicle that has turned over. Such a vehicle can be flipped upright but not entered, and
   scripts can ask for the state too. */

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

/* angle is in radians */
struct s_vehicle_flip_settings
{
	byte unknown00[0x70];
	real angle;
};

/* the part of g_globals_tag that leads to these settings */
struct s_vehicle_flip_globals
{
	byte unknown00[0xf4];
	s_vehicle_flip_settings *settings;
};

// True when the vehicle's up axis rises less than the angle of the settings above the horizontal.
__declspec(noinline)
// @retail 0xf5dc0
bool vehicle_is_overturned(long object_index)
{
	s_vehicle_tilt_view *object = ((s_vehicle_tilt_header *)g_object_headers->data)[object_index & 0xffff].object;

	if (object->up_z < cos(1.5707964f - ((s_vehicle_flip_globals *)g_globals_tag)->settings->angle))
		return true;
	return false;
}
