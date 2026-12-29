/* Ease the movement stick for the first read of a crouch from keys or touch.
   Only the copy for this read changes. The next read gets the full push. */
#ifndef PORT_WINDOW_CROUCH_H
#define PORT_WINDOW_CROUCH_H

/* Stick counts ignored on each axis by input_thumbstick_dead_zone. */
enum { PORT_WINDOW_DEAD_ZONE = 9000 };

static inline int port_crouch_magnitude(short axis)
{
	const int magnitude = axis < 0 ? -axis : axis;
	return magnitude > PORT_WINDOW_DEAD_ZONE ? magnitude - PORT_WINDOW_DEAD_ZONE : 0;
}

/* Scale only the travel past the dead zone, keeping the original sign. */
static inline short port_crouch_scaled(short axis, int magnitude, double scale)
{
	if (!magnitude)
		return axis;
	const int counts = PORT_WINDOW_DEAD_ZONE + (int)(magnitude * scale);
	return (short)(axis < 0 ? -counts : counts);
}

/* Ease the movement stick for a crouch unless the push is already
   within the crouch limit. Keep its direction and round toward rest.

   input_thumbstick_dead_zone removes 9000 counts from each end's travel.
   input_apply_layouts then divides both axes by the larger absolute direction
   cosine. For magnitudes x and y past the dead zone the resulting length is
   proportional to (x*x + y*y) / max(x,y). Keep that below half the travel
   for player_control_read_gamepad. The positive end has the larger gain
   (32767/23767 against 32768/23768), so 11883 counts are safe either way.
   This gives 20883 straight or 14941 on each diagonal axis, and never
   speeds up a walk. */
static inline void port_crouch_stick(short *left_x, short *left_y)
{
	const int x = port_crouch_magnitude(*left_x);
	const int y = port_crouch_magnitude(*left_y);
	const int squared = x * x + y * y;
	const int limit = 11883 * (x > y ? x : y);
	if (squared <= limit)
		return;
	const double scale = (double)limit / squared;
	*left_x = port_crouch_scaled(*left_x, x, scale);
	*left_y = port_crouch_scaled(*left_y, y, scale);
}

#endif
