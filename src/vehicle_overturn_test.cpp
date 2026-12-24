// @flags /O2 /arch:SSE /Gr
/* VEHICLE_OVERTURN_TEST.CPP: an object angle test (an outside function lane A's
   script evaluator 0x2a60f0 needs) */

#include "base_definitions.h"
#include "globals.h"
#include <math.h>

struct s_vehicle_tilt_view
{
	byte unknown00[0x84];
	real value84;
};

struct s_vehicle_tilt_header
{
	byte unknown00[8];
	s_vehicle_tilt_view *object;
};

struct s_vehicle_flip_settings
{
	byte unknown00[0x70];
	real angle;
};

/* g_globals_tag (globals.h) holds these settings at +0xf4 */
struct s_vehicle_flip_globals
{
	byte unknown00[0xf4];
	s_vehicle_flip_settings *settings;
};

__declspec(noinline)
// Tests whether the vehicle up vector has tilted past the configured threshold for flipping it upright.
// @retail 0xf5dc0
bool vehicle_is_overturned(long object_index)
{
	s_vehicle_tilt_view *object = ((s_vehicle_tilt_header *)g_object_headers->data)[object_index & 0xffff].object;

	if (object->value84 < cos(1.5707964f - ((s_vehicle_flip_globals *)g_globals_tag)->settings->angle))
		return true;
	return false;
}
