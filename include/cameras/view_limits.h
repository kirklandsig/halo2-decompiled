/* Horizontal field of view in radians and distance from the point the camera follows, in world units. */

#ifndef VIEW_LIMITS_H
#define VIEW_LIMITS_H

#include "base_definitions.h"

/* Startup sets a 70 degree field of view, with limits of 1 and 110 degrees. */
extern real g_camera_default_fov;
extern real g_camera_minimum_fov;
extern real g_camera_maximum_fov;

/* The camera observer, which moves each player's camera, accepts distances from zero through 50,000 units. */
extern real g_camera_maximum_distance;

#endif
