// Decode a turn in a recorded animation. Check the facing direction against the console's values for each pair
// of angles.
// @only -O2: without optimisation the sines are rounded before they are multiplied.

#include "../../../src/recorded_animation_legacy_fields.cpp"
#include <string.h>
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given)
{
	static byte place[0x100];
	real from[3] = { 0.0f, given[0], given[1] };
	byte *cursor = place;
	recorded_animation_on_shared_angles(place, (word *)from, &cursor);
	memcpy(out, place + offsetof(s_unit_control_input, desired_heading), sizeof(*out));
}

static void port_test(void) { port_check_directions(port_direct); }
