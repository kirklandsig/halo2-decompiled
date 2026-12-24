// @flags /O2 /arch:SSE /Gr
/* The object camera: a camera that scripts place at a marker of a named scenario object. The view from it is
   drawn by render_object_camera_view. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "object_markers.h"

/* The state of the object camera, as it lies in g_object_camera: the object, the object's name in the
   scenario, the string id of the marker, and in `seconds` the field of view in degrees, 0 to leave it as it
   is. The two flags note that the object has no such marker or more than one. */
struct s_object_name_caption
{
	long object_index;
	char name[0x20];
	long string_handle;
	real seconds;
	bool missing_marker;
	bool multiple_markers;
	byte unknown2e[2];
};

extern long g_object_camera[12];
extern byte g_object_camera_replaces_view;
extern transform4x3f *g_real_math_identity_matrix4x3;
struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
transform4x3f *object_nodes_get(long object_index, long *node_count);

/* an object name of the scenario */
struct s_scenario_object_name
{
	char name[0x20];
	byte unknown20[4];
};

struct s_scenario_object_names_view
{
	byte unknown00[0x4c];
	s_scenario_object_name *object_names;
};

struct s_object_name_view
{
	byte unknown00[0xac];
	short name_index;
};

struct s_object_name_header_view
{
	byte unknown00[8];
	s_object_name_view *object;
};

inline void object_name_caption_reset(void)
{
	memset(g_object_camera, 0, sizeof(g_object_camera));
	g_object_camera[0] = NONE;
}

// Turns the object camera off and forgets its object.
// @retail 0x255e0
void object_camera_clear(void)
{
	object_name_caption_reset();
	g_object_camera_replaces_view = false;
}

// Attaches the object camera to a marker of an object. `seconds` is the field of view in degrees, limited to
// 10 to 160; 0 leaves the field of view as it is. NONE as the object turns the camera off.
// @retail 0x25600
void object_camera_set(long object_index, long string_handle, real seconds)
{
	s_scenario_object_names_view *scenario = (s_scenario_object_names_view *)g_scenario;

	object_name_caption_reset();
	g_object_camera_replaces_view = false;

	if (scenario)
	{
		if (object_index != NONE)
		{
			s_object_name_caption *caption = (s_object_name_caption *)g_object_camera;
			s_object_name_view *object = ((s_object_name_header_view *)g_object_headers->data)[object_index & 0xffff].object;

			strncpy(caption->name, scenario->object_names[object->name_index].name, sizeof(caption->name));
			caption->name[sizeof(caption->name) - 1] = 0;
			caption->string_handle = string_handle;
			caption->object_index = object_index;
			real name_caption_dwell = seconds;
			real limit;
			if (name_caption_dwell != 0.0f)
			{
				limit = 10.0f;
				if (!(name_caption_dwell < limit))
				{
					limit = 160.0f;
					if (name_caption_dwell > limit)
					{
						caption->seconds = limit;
						return;
					}
					caption->seconds = name_caption_dwell;
					return;
				}
			}
			else
				limit = 0.0f;
			caption->seconds = limit;
		}
		else
		{
			object_name_caption_reset();
		}
	}
}

// Gives the transform of the camera marker, or of the object's first node when the marker is missing. Without
// either it returns false and the identity matrix, and turns off the camera of an object that has no nodes.
// @retail 0x256f0
bool object_camera_get_transform(transform4x3f *out)
{
	transform4x3f matrix = *g_real_math_identity_matrix4x3;
	bool result = false;
	s_object_name_caption *caption = (s_object_name_caption *)g_object_camera;
	if (g_scenario && caption->object_index != NONE)
	{
		long object_index = caption->object_index;
		s_object_name_view *object = (s_object_name_view *)object_try_get(object_index, (dword)NONE);
		if (object && object->name_index != NONE)
		{
			long marker_name = caption->string_handle;
			if (marker_name)
			{
				s_object_marker markers[2];
				long count = object_find_markers(object_index, marker_name, markers, 2, false);
				if (count > 0)
				{
					matrix = markers[0].matrix;
					result = true;
					if (count > 1 && !caption->multiple_markers)
						caption->multiple_markers = true;
					goto done;
				}
				marker_name = caption->string_handle;
			}
			long node_count = 0;
			transform4x3f *nodes = object_nodes_get(object_index, &node_count);
			if (!caption->missing_marker && marker_name)
				caption->missing_marker = true;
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
	if (out)
		*out = matrix;
	return result;
}
