// @flags /O2 /arch:SSE /Gr
/* Starts the animations of scenery. A piece of scenery can play a named clip from an animation graph (the tag that
   holds the clips of a model), either in place or relative to another object.
   animation_graph_fits_model, at the end, tells whether a graph has as many nodes as a model. Every animation state
   that is set up for a model asks it, not only those of scenery. */

#include "object_dispatch.h"
#include "data_array.h"
#include "animation_graph_lookups.h"
#include "animation_state.h"
#include "object_default_placement.h"
#include "object_base_type.h"
#include "animation_playback_sampling.h"
#include "scenery_animation.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "model_tag.h"
#include "scenery.h"

// Starts a named scenery animation at the requested frame, optionally relative to another object, and returns true
// if it plays. Switching graphs resets playback even if the clip is missing.
// @retail 0x10a660
bool scenery_animation_begin(long scenery_index, long animation_name, short frame, long attached_object_index,
	bool scripted, bool loop, long animation_graph_index)
{
	bool result = false;

	if (scenery_index != NONE && animation_graph_index != NONE && animation_name)
	{
		// The byte offset of the scenery's header in the pool. The object is looked up through it here, in the test
		// below and again after detachment.
		long header_offset = (scenery_index & k_object_pool_index_mask) * sizeof(s_object_header_datum);
		s_scenery_object_datum *scenery = (s_scenery_object_datum *)
			((s_object_header_datum *)(g_object_headers->data + header_offset))->object;
		if (((s_scenery_object_datum *)((s_object_header_datum *)
			(g_object_headers->data + header_offset))->object)->animation_state_offset != NONE)
		{
			s_object_definition *definition = (s_object_definition *)g_tag_instances[scenery->definition_index & k_tag_index_mask].bytes;
			s_animation_state *state = (s_animation_state *)((byte *)scenery + scenery->animation_state_offset);
			if (state->graph_tag_index == animation_graph_index ||
				state->initialize(animation_graph_index, definition->model_tag_index, true))
			{
				c_animation_in_graph animation_id = state->animation_find(animation_name);
				if (animation_id.index != NONE)
				{
					// Scripted clips start with the requested animation. Idle clips can pick a variant.
					long channel_flags = scripted ?
						k_channel_scripted | k_channel_plays_flag : k_channel_usual_flags;
					if (loop)
						channel_flags |= (long)k_channel_loops_flag;
					else
						channel_flags &= ~(long)k_channel_loops_flag;

					if (state->play(animation_id, channel_flags))
					{
						// The channel, the slot that plays the clip, takes its time in seconds.
						animation_channel_set_time(&state->channels[_animation_channel_base],
							(real)frame * (1.0f / k_animation_frames_per_second));
						scenery->flags &= ~k_scenery_default_animation_playing_flag;
						object_make_active(scenery_index);
						scenery->attached_object_index = attached_object_index;

						// Reset the scenery to the origin. scenery_adjust_root_matrix then places it
						// relative to the reference object's first node.
						if (attached_object_index != NONE)
						{
							object_detach_by_type(scenery_index);
							if (TEST_FIELD_BIT(scenery->physics_active))
								object_physics_remove_from_world(scenery_index);
							object_set_position_and_axes(scenery_index, g_real_math_origin3d,
								g_real_math_forward3d, g_real_math_up3d, NULL, false);
							object_wake_with_parents(scenery_index);
							// This view of the object names its placement bits.
							s_object_default_placement_view *placed = (s_object_default_placement_view *)
								((s_object_header_datum *)(g_object_headers->data + header_offset))->object;
							placed->is_placement_hidden = false;
							if (!TEST_FIELD_BIT(placed->is_in_clusters) &&
								g_object_globals && g_object_globals->structure_loaded)
								object_add_to_clusters(scenery_index, 0);
							object_make_active(scenery_index);
						}

						// Update the pose and bounds immediately, before the next physics tick.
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

/* Returns true if the animation graph and the model have the same number of nodes, and false for a graph index of
   NONE. graph_tag_get only looks an index up in g_tag_instances, so it finds the model tag as well. As in the
   original, the graph's count is cut to a short.
   This check stays separate from s_animation_state::initialize to match the original's code. */
bool animation_graph_fits_model(long graph_tag_index, long model_tag_index)
{
	bool result = false;
	if (graph_tag_index != NONE)
		result = (short)graph_tag_get(graph_tag_index)->node_count ==
			((s_model_tag_view *)graph_tag_get(model_tag_index))->node_count;
	return result;
}
