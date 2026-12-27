/* Startup sets the camera limits here. The PC version also sets the other values that the original's start-up code
   stores (port_startup_values.h). */

#include "base_definitions.h"
#include "view_limits.h"

#define k_camera_default_fov_radians 1.2217305f
#define k_camera_minimum_fov_radians 0.017453292f
#define k_camera_maximum_fov_radians 1.9198621f
#define k_camera_maximum_distance 50000.0f

/* The field of view defaults to 70 degrees and ranges from 1 to 110 degrees, stored in radians.
   The distance limit applies to how far the camera steps back after adding the offset. */
real g_camera_default_fov;
real g_camera_minimum_fov;
real g_camera_maximum_fov;
real g_camera_maximum_distance;

struct c_view_limits_initializer
{
	c_view_limits_initializer()
	{
		g_camera_default_fov = k_camera_default_fov_radians;
		g_camera_minimum_fov = k_camera_minimum_fov_radians;
		g_camera_maximum_fov = k_camera_maximum_fov_radians;
		g_camera_maximum_distance = k_camera_maximum_distance;
	}
};

static c_view_limits_initializer initialize_view_limits;

#include "port_startup_values.h"
