// @flags /O2 /arch:SSE /Gr
/* SCENERY_ANIMATION.CPP: starts an animation on a scenery object's own
   animation state, optionally relative to another object */

#include "object_dispatch.h"
#include "data_array.h"
#include "animation_graph_lookups.h"
#include "animation_state.h"
#include "object_default_placement.h"
#include "scenery_animation.h"

void animation_channel_set_time(c_animation_channel *channel, real seconds);

/* plays the named animation of a graph on a scenery object from a frame;
   with an object to follow it is placed relative to that object */
// @retail 0x10a660
bool scenery_animation_begin(long scenery_index, long animation_name, short frame, long attached_object_index, bool interpolate, bool loop, long animation_graph_index)
{
	bool result = false;

	if (scenery_index != NONE && animation_graph_index != NONE && animation_name)
	{
		long header_offset = (scenery_index & 0xffff) * sizeof(s_object_header_datum);
		s_scenery_object_datum *scenery = (s_scenery_object_datum *)((s_object_header_datum *)(g_object_headers->data + header_offset))->object;
		if (((s_scenery_object_datum *)((s_object_header_datum *)(g_object_headers->data + header_offset))->object)->animation_state_offset != NONE)
		{
			s_object_definition *definition = (s_object_definition *)g_tag_instances[scenery->definition_index & 0xffff].bytes;
			s_animation_state *state = (s_animation_state *)((byte *)scenery + scenery->animation_state_offset);
			if (state->graph_tag_index == animation_graph_index ||
				state->initialize(animation_graph_index, definition->model_tag_index, true))
			{
				c_animation_in_graph animation_id = state->animation_find(animation_name);
				if (animation_id.index != NONE)
				{
					long channel_flags = interpolate ? 0x4001 : 0x3f;
					if (loop)
						channel_flags |= 2;
					else
						channel_flags &= ~2;

					if (state->play(animation_id, channel_flags))
					{
						animation_channel_set_time(&state->channels[0], (real)frame * (1.0f / 30.0f));
						scenery->flags &= ~1;
						object_make_active(scenery_index);
						scenery->attached_object_index = attached_object_index;
						if (attached_object_index != NONE)
						{
							object_detach_by_type(scenery_index);
							if (TEST_FIELD_BIT(scenery->physics_active))
								object_physics_remove_from_world(scenery_index);
							object_set_position_and_axes(scenery_index, g_real_math_origin3d, g_real_math_forward3d, g_real_math_up3d, NULL, false);
							object_wake_with_parents(scenery_index);
							s_object_default_placement_view *placed = (s_object_default_placement_view *)
								((s_object_header_datum *)(g_object_headers->data + header_offset))->object;
							placed->hidden = false;
							if (!TEST_FIELD_BIT(placed->is_in_clusters) && g_object_globals && *(byte *)g_object_globals)
								object_add_to_clusters(scenery_index, 0);
							object_make_active(scenery_index);
						}
						object_set_physics_at_rest(scenery_index, true);
						object_refresh_nodes_and_bounds(scenery_index);
						result = true;
					}
				}
			}
		}
	}

	return result;
}

/* whether an animation graph has as many nodes as the model it animates; it
   lives in this file (not inline) so that only link-time code generation
   inlines it into s_animation_state::initialize (0x1cb0d0), as in retail */
bool animation_graph_fits_model(long graph_tag_index, long model_tag_index)
{
	bool result = false;
	if (graph_tag_index != NONE)
		result = (short)graph_tag_get(graph_tag_index)->node_count == *(long *)((byte *)graph_tag_get(model_tag_index) + 0x78);
	return result;
}
