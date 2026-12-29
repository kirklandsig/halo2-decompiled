// @flags /O2 /arch:SSE /Gr
/* Players can try to flip an overturned vehicle upright instead of entering it. Scripts can also
   test whether the vehicle is overturned. */

#include "base_definitions.h"
#include "globals.h"
#include <math.h>
#include "object_datum.h"
#include "vehicle_overturn_test.h"
#include "player_control_gamepad_input.h"

#define k_vehicle_upright_angle 1.5707964f

// Tells whether the vehicle's up axis lies below the angle above horizontal at which players can flip it.
// The test compares the axis's vertical component with the sine of that angle.
__declspec(noinline)
// @retail 0xf5dc0
bool vehicle_is_overturned(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

	if (object->up.k < cos(k_vehicle_upright_angle -
		((s_player_look_settings *)g_globals_tag->player_control_bytes)->minimum_up_angle))
		return true;
	return false;
}
