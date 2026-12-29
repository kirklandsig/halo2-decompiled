// @flags /O2 /arch:SSE /Gr
/* The object camera, which scripts place at a marker (an attachment point) on a named scenario object.
   object_camera_set stores its settings, object_camera_clear turns it off and object_camera_get_transform finds where
   it stands. render_object_camera_view in fullscreen_passes.cpp draws the view and copies it to a texture
   if a screen-copy target is available. During a cutscene it could replace the player's view if
   g_object_camera_replaces_view were set, but nothing sets it. */

#include "location_queries.h"
#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "object_markers.h"
#include "object_camera.h"
#include "hs_game_evaluators.h"
#include "character_physics_walking.h"
#include "object_datum.h"
#include "scenario_named_objects.h"
#include "object_queries.h"
#include "object_nodes_access.h"

enum
{
	k_camera_marker_limit = 2  // A second match tells us the marker name is ambiguous.
};

#define k_object_camera_minimum_fov_degrees 10.0f
#define k_object_camera_maximum_fov_degrees 160.0f

// The camera's settings, which g_object_camera stores as an array of longs. Nothing reads the name or acts on the
// two marker flags.
struct s_object_camera
{
	long object_index;
	char name[k_scenario_object_name_length];
	long marker_name; /* A string ID, or zero for the object's first node. */
	real field_of_view_degrees; /* Zero keeps the renderer's angle. */
	bool missing_marker; /* A named lookup failed since the last reset. */
	bool multiple_markers; /* A lookup found multiple visible matches since the last reset. */
	byte padding[2];
};

CHECK_SIZE(s_object_camera, sizeof(g_object_camera));
CHECK_OFFSET(s_object_camera, field_of_view_degrees, 0x28);

// Clears the settings and leaves the camera without an object.
inline void object_camera_reset(void)
{
	memset(g_object_camera, 0, sizeof(g_object_camera));
	((s_object_camera *)g_object_camera)->object_index = NONE;
}

// Turns the object camera off and forgets its object.
// @retail 0x255e0
void object_camera_clear(void)
{
	object_camera_reset();
	g_object_camera_replaces_view = false;
}

// Places the camera at a marker on a scenario object, which must exist and have a name in the scenario.
// A zero marker name selects the object's first node (a node is a moving part of the model).
// Passing NONE for the object or having no loaded scenario turns the camera off.
// A zero angle keeps the renderer's vertical field of view. Other angles are clamped to 10 through 160 degrees.
// @retail 0x25600
void object_camera_set(long object_index, long marker_name, real field_of_view_degrees)
{
	// The name table views the scenario's object names as fixed-length strings.
	s_scenario_name_table *scenario = (s_scenario_name_table *)g_scenario;

	object_camera_reset();
	g_object_camera_replaces_view = false;

	if (scenario)
	{
		if (object_index != NONE)
		{
			s_object_camera *camera = (s_object_camera *)g_object_camera;
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

			strncpy(camera->name, scenario->object_names[object->name_index].name,
				sizeof(camera->name));
			camera->name[sizeof(camera->name) - 1] = 0;
			camera->marker_name = marker_name;
			camera->object_index = object_index;
			// Zero is stored as it is. The limits are written out in this form to match the original's code.
			real name_caption_dwell = field_of_view_degrees;
			real limit;
			if (name_caption_dwell != 0.0f)
			{
				limit = k_object_camera_minimum_fov_degrees;
				if (!(name_caption_dwell < limit))
				{
					limit = k_object_camera_maximum_fov_degrees;
					if (name_caption_dwell > limit)
					{
						camera->field_of_view_degrees = limit;
						return;
					}
					camera->field_of_view_degrees = name_caption_dwell;
					return;
				}
			}
			else
				limit = 0.0f;
			camera->field_of_view_degrees = limit;
		}
		else
		{
			// The off path repeats the reset even though the camera is already clear.
			object_camera_reset();
		}
	}
}

// Finds the camera's world position and axes and returns true on success. A non-null transform
// receives the view on success or the identity matrix on failure. A parent or holder can supply
// the first visible matching marker. An unnamed or missing marker selects the object's first node.
// If that node is missing, the camera turns off.
// @retail 0x256f0
bool object_camera_get_transform(transform4x3f *transform)
{
	transform4x3f matrix = *g_real_math_identity_matrix4x3;
	bool result = false;
	s_object_camera *camera = (s_object_camera *)g_object_camera;
	if (g_scenario && camera->object_index != NONE)
	{
		long object_index = camera->object_index;
		// A type mask of NONE accepts every kind of object.
		s_object_common_datum *object = (s_object_common_datum *)object_try_get(object_index, (dword)NONE);
		if (object && object->name_index != NONE)
		{
			long marker_name = camera->marker_name;
			if (marker_name)
			{
				s_object_marker markers[k_camera_marker_limit];
				long count = object_find_markers(object_index, marker_name, markers, k_camera_marker_limit, false);
				if (count > 0)
				{
					matrix = markers[0].matrix;
					result = true;
					if (count > 1 && !camera->multiple_markers)
						camera->multiple_markers = true;
					goto done;
				}
				marker_name = camera->marker_name;
			}

			// Fall back to the requested object's first node.
			long node_count = 0;
			transform4x3f *nodes = object_nodes_get(object_index, &node_count);
			if (!camera->missing_marker && marker_name)
				camera->missing_marker = true;
			if (node_count > 0)
			{
				matrix = nodes[0];
				result = true;
			}
			else
				object_camera_clear();
		}
	}
done:
	if (transform)
		*transform = matrix;
	return result;
}
