// @flags /O2 /arch:SSE /Gr
/* How an actor learns about an object that it does not perceive itself: from another actor, from a sound or
   from the state of the object. */

#include "base_definitions.h"
#include "globals.h"
#include "props.h"
#include "real_math_types.h"
#include "prop_tracking_samples.h"
#include "x87_round.h"

struct s_object_motion_view;

long actor_resolve_object_prop(long object_index, long actor_index, bool create);
bool __stdcall actor_notice_prop(long actor_index, long prop_ref_index, short priority);
bool prop_ref_can_be_remembered(s_prop_datum *datum);
void actor_remember_prop(long prop_ref_index);
void prop_search_reset(long prop_ref_index);
void actor_announce_heard_prop(long prop_ref_index, long actor_index, bool noticed);
void prop_sample_object_motion(long object_index, s_object_motion_view *result);
real vector3f_normalize_get_length(vector3f *v);

/* the tracking view of a prop reference, or NULL if it has none */
PRIVATE __forceinline s_prop_tracking_view *prop_ref_tracking_view(s_prop_datum *datum)
{
	s_prop_tracking_view *result = NULL;
	if (datum->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(datum->tracking_index);
		if (tracking)
		{
			result = &tracking->view;
		}
	}
	return result;
}

PRIVATE __forceinline real point_distance_squared(point3f const *a, point3f const *b)
{
	vector3f offset;
	vector3d_from_points3d(a, b, &offset);
	return offset.i * offset.i + offset.j * offset.j + offset.k * offset.k;
}

// Updates what an actor knows about an object unless it perceives the object now (states 1 and 2). The
// knowledge comes from another actor's prop reference (reference_index) if that is newer, else from the
// object itself. Type 2 means that the actor heard the object. A tracked object is remembered for 30
// seconds, and the search for it starts anew when it is farther from the remembered position than 1.5, plus
// half of what its distance exceeds 10. Returns false only when the actor can't keep a prop for the object.
// reference_actor_index is not used.
// @retail 0x25d020
bool __stdcall actor_update_object_knowledge(long actor_index, long object_index, long type, long prop_ref_argument,
	long reference_actor_index, long reference_index)
{
	/* the volatile reference matches the original's code */
	long volatile &prop_ref_index = prop_ref_argument;
	bool result = false;
	s_prop_datum *reference = NULL;
	short priority = 2;
	bool noticed = false;
	if (reference_index != NONE)
	{
		reference = prop_ref_get(reference_index);
		priority = reference->tracking_priority;
	}
	if (prop_ref_index == NONE)
	{
		long found = actor_resolve_object_prop(object_index, actor_index, true);
		prop_ref_index = found;
		if (found == NONE)
			goto not_found;
	}
	s_prop_datum *datum = prop_ref_get(prop_ref_argument);
	s_actor_object_observation *state = prop_state_get_from_ref(datum);
	s_prop_tracking_view *view = prop_ref_tracking_view(datum);
	if (!(datum->state >= 1 && datum->state <= 2))
	{
		if (datum->state < 1)
		{
			actor_notice_prop(actor_index, prop_ref_index, priority);
			view = prop_ref_tracking_view(datum);
			state = prop_state_get_from_ref(datum);
			noticed = true;
		}
		if (prop_ref_can_be_remembered(datum))
		{
			if (noticed)
				actor_remember_prop(prop_ref_index);
			if (reference_index != NONE)
			{
				s_actor_object_observation *reference_state = prop_state_get_from_ref(reference);
				if (state != reference_state && reference_state->sample_ticks > state->sample_ticks)
				{
					*state = *reference_state;
					if (view)
					{
						s_prop_tracking_view *reference_view = prop_view_get_from_node((s_prop_node *)reference);
						if (reference_view)
							view->search_direction = reference_view->search_direction;
					}
					s_actor_perception_origin sample;
					if (actor_get_perception_origin(actor_index, &sample, &state->position))
						datum->distance = distance3d(&sample.position, &state->position);
				}
			}
			else if (state->sample_ticks < g_game_time_globals->game_time)
			{
				s_prop_motion_sample motion;
				s_actor_perception_origin sample;
				prop_sample_object_motion(datum->object_index, (s_object_motion_view *)&motion);
				if (actor_get_perception_origin(actor_index, &sample, &prop_state_get_from_ref(datum)->position))
					prop_ref_update_tracking(actor_index, prop_ref_index, &sample, &motion, true);
			}
			if (view)
			{
				view->memory_remaining_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 30.f);
				real radius;
				if (datum->distance < 10.f)
					radius = 1.5f;
				else
					radius = (datum->distance - 10.f) * 0.5 + 1.5;
				if (!noticed)
				{
					if (!view->has_remembered_position || point_distance_squared(&state->position, &view->remembered_position) > radius * radius)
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
		switch ((short)type)
		{
		case 2:
		{
			long prop = prop_ref_index;
			actor_announce_heard_prop(prop, actor_index, noticed);
			break;
		}
		}
	}
	if (view)
		*(real *)((byte *)view + 0x3c) = actor_score_target(actor_index, prop_ref_index);
	result = true;
not_found:
	return result;
}
