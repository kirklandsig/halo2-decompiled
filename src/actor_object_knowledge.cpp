// @flags /O2 /arch:SSE /Gr
/* ACTOR_OBJECT_KNOWLEDGE.CPP: bringing an actor's prop of an object up to date
   without perceiving it (docs/prop_tracking_samples.md) */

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

/* the view of a prop_ref's tracking, if it has one */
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

/* the squared distance between two points */
PRIVATE __forceinline real point_distance_squared(point3f const *a, point3f const *b)
{
	vector3f offset;
	vector3d_from_points3d(a, b, &offset);
	return offset.i * offset.i + offset.j * offset.j + offset.k * offset.k;
}

// Updates knowledge of an unseen object from another actor or from the object itself and refreshes its score.
// @retail 0x25d020
bool __stdcall actor_update_object_knowledge(long actor_index, long object_index, long type, long prop_ref_argument,
	long reference_actor_index, long reference_index)
{
	/* retail reads the prop_ref from its argument slot at each use */
	long volatile &prop_ref_index = prop_ref_argument;
	bool result = false;
	s_prop_datum *reference = NULL;
	short priority = 2;
	bool noticed = false;
	if (reference_index != NONE)
	{
		reference = prop_ref_get(reference_index);
		priority = reference->unknown1a;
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
				if (state != reference_state && reference_state->unknown00 > state->unknown00)
				{
					*state = *reference_state;
					if (view)
					{
						s_prop_tracking_view *reference_view = prop_view_get_from_node((s_prop_node *)reference);
						if (reference_view)
							view->unknown94 = reference_view->unknown94;
					}
					s_actor_perception_origin sample;
					if (actor_get_perception_origin(actor_index, &sample, &state->position))
						datum->unknown28 = distance3d(&sample.field_c, &state->position);
				}
			}
			else if (state->unknown00 < g_game_time_globals->game_time)
			{
				s_prop_motion_sample motion;
				s_actor_perception_origin sample;
				prop_sample_object_motion(datum->object_index, (s_object_motion_view *)&motion);
				if (actor_get_perception_origin(actor_index, &sample, &prop_state_get_from_ref(datum)->position))
					prop_ref_update_tracking(actor_index, prop_ref_index, &sample, &motion, true);
			}
			if (view)
			{
				view->unknown8e = (short)real_to_long(g_game_time_globals->field_2_3 * 30.f);
				real radius;
				if (datum->unknown28 < 10.f)
					radius = 1.5f;
				else
					radius = (datum->unknown28 - 10.f) * 0.5 + 1.5;
				if (!noticed)
				{
					if (!view->unknowna2 || point_distance_squared(&state->position, &view->unknowna4) > radius * radius)
					{
						prop_search_reset(prop_ref_index);
						if (view->unknowna2)
						{
							vector3d_from_points3d(&view->unknowna4, &state->position, &view->unknown94);
							vector3f_normalize_get_length(&view->unknown94);
						}
						else
							view->unknown94 = *g_real_math_zero_vector3d;
						view->unknowna4 = state->position;
						view->unknowna2 = true;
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
