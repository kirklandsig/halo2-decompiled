// @flags /O2 /arch:SSE /Gr
/* Players can try to flip an overturned vehicle upright instead of entering it. Scripts can also
   test whether the vehicle is overturned. */

#include "base_definitions.h"
#include "globals.h"
#include <math.h>
#include "object_datum.h"
#include "vehicle_overturn_test.h"

#define k_vehicle_upright_angle 1.5707964f

// The player control settings give the minimum angle above horizontal in radians.
struct s_vehicle_flip_settings
{
	byte unknown00[0x70];
	real minimum_up_angle;
};
CHECK_OFFSET(s_vehicle_flip_settings, minimum_up_angle, 0x70);
CHECK_SIZE(s_vehicle_flip_settings, 0x74);

// Compare the vertical component of the up axis with the threshold for offering a flip.
__declspec(noinline)
// @retail 0xf5dc0
bool vehicle_is_overturned(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

	if (object->up.k < cos(k_vehicle_upright_angle -
		((s_vehicle_flip_settings *)g_globals_tag->player_control)->minimum_up_angle))
		return true;
	return false;
}
