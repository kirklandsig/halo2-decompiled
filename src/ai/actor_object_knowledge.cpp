// @flags /O2 /arch:SSE /Gr
/* How an actor learns about an object that it does not perceive itself: from another actor, from a sound or
   from the state of the object. The listener's prop reference links it to the group's record of
   that object or swarm. */

#include "base_definitions.h"
#include "globals.h"
#include "props.h"
#include "real_math_types.h"
#include "prop_tracking_samples.h"
#include "x87_round.h"
#include "actor_object_knowledge.h"
#include "actor_props.h"
#include "actor_threat_assessment.h"
#include "vector_magnitudes.h"

enum { k_reported_prop_priority = 2 };

#define k_prop_memory_seconds 30.f
#define k_search_radius_growth_distance 10.f
#define k_base_search_radius 1.5f
// Double-precision copy of k_base_search_radius to match the original's code.
#define k_base_search_radius_double 1.5
#define k_search_radius_growth 0.5

// Returns the listener's tracking view, or NULL if the listener has no tracking record.
// This lookup stays inline. The reporting actor uses prop_view_get_from_ref.
PRIVATE __forceinline s_prop_tracking_view *prop_ref_tracking_view(s_prop_ref *prop_ref)
{
	s_prop_tracking_view *result = NULL;
	if (prop_ref->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(prop_ref->tracking_index);
		if (tracking)
		{
			result = &tracking->view;
		}
	}
	return result;
}

// Returns the squared distance between two points.
PRIVATE __forceinline real point_distance_squared(point3f const *first, point3f const *second)
{
	vector3f offset;
	vector3d_from_points3d(first, second, &offset);
	return offset.i * offset.i + offset.j * offset.j + offset.k * offset.k;
}

// Update what the listener knows about an object and return true if it has a prop reference.
// The listener is the actor at actor_index.
// The observation can stay unchanged. Return false only if the reference cannot be found
// or created. The source prop reference supplies the report. Without one, the listener
// can sample the object itself. Only the knowledge_type _knowledge_heard has an effect of its own.
// The listener can then announce the sound, unless it perceives the object or has just lost it.
// reference_actor_index is unused.
// @retail 0x25d020
bool __stdcall actor_update_object_knowledge(long actor_index, long object_index, long knowledge_type, long listener_prop_ref_index,
	long reference_actor_index, long source_prop_ref_index)
{
	/* The volatile reference matches the original's code. Assigning a newly found index here also updates
	   listener_prop_ref_index. */
	long volatile &prop_ref_index = listener_prop_ref_index;
	bool result = false;
	s_prop_ref *source = NULL;
	short priority = k_reported_prop_priority;
	bool is_first_notice = false;

	// Use the source's priority if the listener needs to notice the prop.
	if (source_prop_ref_index != NONE)
	{
		source = prop_ref_get(source_prop_ref_index);
		priority = source->tracking_priority;
	}
	if (prop_ref_index == NONE)
	{
		long found = actor_resolve_object_prop(object_index, actor_index, true);
		prop_ref_index = found;
		if (found == NONE)
			goto not_found;
	}

	// A current or just-lost sighting takes precedence over a report, sample or heard notice.
	s_prop_ref *prop_ref = prop_ref_get(listener_prop_ref_index);
	s_actor_object_observation *state = prop_observation_get_from_ref(prop_ref);
	s_prop_tracking_view *view = prop_ref_tracking_view(prop_ref);
	if (!(prop_ref->state >= _prop_perceived && prop_ref->state <= _prop_just_lost))
	{
		if (prop_ref->state < _prop_perceived)
		{
			// First notice samples the object even when another actor supplies a report.
			// That sample can be newer than the report. First notice can also allocate tracking
			// and move the observation into the actor's own record, so look up both again.
			actor_notice_prop(actor_index, prop_ref_index, priority);
			view = prop_ref_tracking_view(prop_ref);
			state = prop_observation_get_from_ref(prop_ref);
			is_first_notice = true;
		}
		if (prop_ref_can_be_remembered(prop_ref))
		{
			if (is_first_notice)
				actor_remember_prop(prop_ref_index);

			// Copy only newer observations. The distance belongs to the listener.
			if (source_prop_ref_index != NONE)
			{
				s_actor_object_observation *source_state = prop_observation_get_from_ref(source);
				if (state != source_state && source_state->sample_ticks > state->sample_ticks)
				{
					*state = *source_state;
					if (view)
					{
						s_prop_tracking_view *source_view = prop_view_get_from_ref(source);
						if (source_view)
							view->search_direction = source_view->search_direction;
					}
					s_actor_perception_origin origin;
					if (actor_get_perception_origin(actor_index, &origin, &state->position))
						prop_ref->distance = distance3d(&origin.position, &state->position);
				}
			}
			else if (state->sample_ticks < g_game_time_globals->game_time)
			{
				// Without a report, sample the object if the observation predates this tick.
				s_prop_motion_sample motion;
				s_actor_perception_origin origin;
				prop_sample_object_motion(prop_ref->object_index, &motion);
				if (actor_get_perception_origin(actor_index, &origin, &prop_observation_get_from_ref(prop_ref)->position))
					prop_ref_update_tracking(actor_index, prop_ref_index, &origin, &motion, true);
			}
			if (view)
			{
				view->memory_remaining_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_prop_memory_seconds);
				// Refresh memory even if the report was stale. More distant props can move farther
				// from the remembered position before the search starts over.
				real radius;
				if (prop_ref->distance < k_search_radius_growth_distance)
					radius = k_base_search_radius;
				else
					radius = (prop_ref->distance - k_search_radius_growth_distance) * k_search_radius_growth + k_base_search_radius_double;

				if (!is_first_notice)
				{
					if (!view->has_remembered_position ||
						point_distance_squared(&state->position, &view->remembered_position) > radius * radius)
					{
						prop_search_reset(prop_ref_index);
						if (view->has_remembered_position)
						{
							vector3d_from_points3d(&view->remembered_position, &state->position, &view->search_direction);
							vector3f_normalize_get_length(&view->search_direction);
						}
						else
							view->search_direction = *g_real_math_zero_vector3d;
						view->remembered_position = state->position;
						view->has_remembered_position = true;
					}
				}
			}
		}
		switch ((short)knowledge_type)
		{
		case _knowledge_heard:
		{
			long heard_prop_ref_index = prop_ref_index;
			actor_announce_heard_prop(heard_prop_ref_index, actor_index, is_first_notice);
			break;
		}
		}
	}

	// Reconsider the target even if the observation did not change.
	if (view)
		view->target_score = actor_score_target(actor_index, prop_ref_index);
	result = true;
not_found:
	return result;
}
