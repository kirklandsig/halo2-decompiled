// Checks the facing direction decoded from yaw and pitch in a recorded animation against the console's values.
// @only -O2: without optimization the sine and cosine values round before multiplication.

#include "../../../src/recorded_animation_legacy_fields.cpp"
#include <string.h>
#include "check.h"
#include "directions.h"

static void port_direct(vector3f *out, real const *given)
{
	static byte place[0x100];
	/* The event header precedes yaw and pitch. This test calls the angle reader directly.
	   With type zero the reader writes the facing direction, although the decoder skips that event type. */
	real from[3] = { 0.0f, given[0], given[1] };
	byte *cursor = place;
	recorded_animation_on_shared_angles(
		(s_unit_control_input *)place, (s_recorded_animation_legacy_header const *)from, &cursor);
	memcpy(out, place + offsetof(s_unit_control_input, desired_heading), sizeof(*out));
}

static void port_test(void) { port_check_directions(port_direct); }
