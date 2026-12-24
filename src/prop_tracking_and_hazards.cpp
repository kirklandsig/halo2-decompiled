// @flags /O2 /arch:SSE /Gr
/* How an actor keeps up with the objects around it (its props, see props.h): which ones it checks for sight,
   when it notices, loses, remembers and forgets them, and which eight it tracks closely. The file also picks
   the one hazard that the actor may dive away from: a unit, a projectile, a vehicle or a wreck. */

#include "base_definitions.h"
#include <stdlib.h>
#include "globals.h"
#include "ai_dialogue_requests.h"
#include "prop_tracking_samples.h"
#include "ai_clumps.h"
#include <string.h>
#include "vector_products.h"

#include "object_masks_storage.h"
#define MAX(a, b) ((a) > (b) ? (a) : (b))

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
bool game_is_team_hostile(short team, short other_team);
void actor_set_dive_eligibility(long actor_index, long prop_ref_index);
point3f *object_get_world_position(long object_index, point3f *position);
real vector3f_normalize_get_length(vector3f *vector);
long prop_classify_facing(vector3f const *direction, vector3f const *facing, real distance);
short ai_player_index_get(long player_index);
void clump_record_player_contact(long actor_index);
long actor_resolve_object_prop(long object_index, long actor_index, bool create);
bool prop_state_update_from_object(s_actor_object_observation *state, long object_index, short value, s_prop_motion_sample *motion);
void prop_mark_unreachable(long prop_index, long actor_index, bool active);
bool __stdcall actor_consider_vehicle_hazard(long actor_index, long prop_index);
bool __stdcall actor_consider_unit_hazard(long actor_index, long prop_index);
void object_root_read_velocities(long object_index, vector3f *linear, vector3f *angular);
void unit_get_aim_direction(long unit_index, vector3f *vector);
__declspec(noinline) long unit_animation_get_overlay_name(long object_index);
struct s_swarm_observer_context;
long swarm_choose_tracked_creature(long object_index, s_swarm_observer_context const *context, long target_index);
__forceinline long real_to_long(real value);
s_actor_object_observation *prop_state_get_by_index(long prop_ref_index);
long unit_animation_get_name(long object_index);
real unit_animation_get_elapsed_time(long object_index, real *duration);
long game_time_seconds_to_ticks(real seconds);
long actor_find_known_prop(long actor_index, long object_index);
bool object_has_pending_region_damage(long object_index, short *output_index);
bool actor_behavior_queue_request(long index, short a, short b, long unknown, short c, short d, short e);
bool __stdcall actor_update_object_knowledge(long actor_index, long object_index, long type,
	long prop_index, long a, long b);

/* The fields of an actor's hazard, from +0x358: the type (1 a unit, 2 a projectile, 3 a moving vehicle, 4 a
   wreck about to explode, 0 none), whose it is (+0x35a: 0 an enemy's or nobody's, 1 a friend's, 2 the actor's
   own), whether the actor may dive (+0x35c), whether it is attached to the actor (+0x35e), the object
   (+0x360), its owner (+0x364) and prop_ref (+0x368), the danger radius (+0x36c), position (+0x370) and
   velocity (+0x37c), the position in 1.5 seconds (+0x388), the distance (+0x394), the squared distance to the
   middle of the path (+0x398), the radius around that middle which covers the path (+0x39c), the middle
   (+0x3a0), and the ticks until it goes off, NONE if unknown (+0x3ac). A new hazard replaces one of a lower
   type, or one of its own type that is farther away. */

// Updates the actor's hazard: where it is, its path over the next 1.5 seconds and the ticks until it goes
// off. The hazard ends when its object or prop_ref is gone, when a wreck has no damage pending any more, or
// when a vehicle is slower than 0.2 or farther away than its radius plus 10. A hazard that the actor does not
// perceive becomes known to it if it is not an enemy's or if it is attached. An attached one makes the actor
// call out (line 0xae) and asks for threat aggression (0x19) and the panic of
// g_actor_behavior_flee_projectile (0xc). The code under related never runs, because related is set only
// together with active.
// @retail 0x265680
void __stdcall actor_update_tracked_hazard(long actor_index)
{
	byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
	if (*(short *)(actor + 0x358) <= 0) return;
	byte *object = (byte *)object_try_get(*(long *)(actor + 0x360), NONE);
	if (!object) { *(short *)(actor + 0x358) = 0; return; }
	point3f &position = *(point3f *)(actor + 0x370);
	object_get_world_position(*(long *)(actor + 0x360), &position);
	vector3f &velocity = *(vector3f *)(actor + 0x37c);
	velocity = *(vector3f *)(object + 0x88);
	point3f &midpoint = *(point3f *)(actor + 0x3a0);
	s_actor_perception_origin context;
	if (actor_get_perception_origin(actor_index, &context, &position))
	{
		vector3f offset;
		vector3d_from_points3d(&context.position, &position, &offset);
		*(real *)(actor + 0x394) = (real)sqrt(length_sq3f(&offset));
		real dx = midpoint.x - context.position.x;
		real dy = midpoint.y - context.position.y;
		real dz = midpoint.z - context.position.z;
		*(real *)(actor + 0x398) = dx * dx + dy * dy + dz * dz;
	}
	point3f &prediction = *(point3f *)(actor + 0x388);
	prediction.x = velocity.i * 1.5f + position.x;
	prediction.y = velocity.j * 1.5f + position.y;
	prediction.z = velocity.k * 1.5f + position.z;
	point3f const *origin = (point3f const *)(actor + 0x370);
	point3f_midpoint(origin, &prediction, &midpoint);
	vector3f offset;
	vector3d_from_points3d((point3f const *)(actor + 0x3a0), &position, &offset);
	*(real *)(actor + 0x39c) = (real)sqrt(length_sq3f(&offset)) + *(real *)(actor + 0x36c);
	s_record_pool *references = g_prop_references;
	byte *reference = record_pool_lookup(references, *(long *)(actor + 0x368));
	if (!reference) { *(short *)(actor + 0x358) = 0; return; }
	bool related = false;
	bool attached = false;
	bool active = *(short *)(reference + 0x24) >= 1 && *(short *)(reference + 0x24) <= 2;
	switch (*(short *)(actor + 0x358))
	{
	case 2:
		if (*(long *)(actor + 0x18) != NONE && *(long *)(object + 0x14) == *(long *)(actor + 0x18))
			attached = true;
		if (*(real *)(object + 0x158) > 0.0f && *(real *)(object + 0x15c) > 0.0f)
			*(short *)(actor + 0x3ac) = (short)real_to_long((1.0f - *(real *)(object + 0x158)) / *(real *)(object + 0x15c));
		else *(short *)(actor + 0x3ac) = NONE;
		if (attached && !actor[0x35e])
			ai_dialogue_request_actor_line(0xae, actor_index, NULL, *(long *)(actor + 0x360), NONE);
		break;
	case 4:
		{
			short index = NONE;
			if (object_has_pending_region_damage(*(long *)(actor + 0x360), &index)) *(short *)(actor + 0x3ac) = index;
			else { *(short *)(actor + 0x3ac) = NONE; *(short *)(actor + 0x358) = 0; }
		}
		break;
	case 3:
		{
			vector3f const &v = *(vector3f *)(object + 0x88);
			byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
			if (0.2f * 0.2f > v.i * v.i + v.j * v.j + v.k * v.k ||
				*(real *)(actor + 0x394) > *(real *)(definition + 4) + 10.0f)
				*(short *)(actor + 0x358) = 0;
			else if (active) goto finished;
			else if (*(long *)(object + 0x248) != NONE)
			{
				long index = actor_find_known_prop(actor_index, *(long *)(object + 0x248));
				if (index != NONE)
				{
					byte *other = references->data + (index & 0xffff) * 0x3c;
					active = *(short *)(other + 0x24) >= 1 && *(short *)(other + 0x24) <= 2;
					related = active;
				}
			}
		}
		break;
	case 1:
		if (unit_animation_get_name(*(long *)(actor + 0x360)) == 0xc000043)
		{
			real duration;
			real elapsed = unit_animation_get_elapsed_time(*(long *)(actor + 0x360), &duration);
			*(short *)(actor + 0x3ac) = (short)game_time_seconds_to_ticks(duration - elapsed);
		}
		else *(short *)(actor + 0x3ac) = NONE;
		break;
	}
	if (!active)
	{
		if (related && *(short *)(actor + 0x684) <= 0)
		{
			*(short *)(actor + 0x686) = (short)real_to_long((real)g_game_time_globals->ticks_per_second * 2.0f);
			*(short *)(actor + 0x688) = 5;
			*(short *)(actor + 0x684) = 0;
		}
		if (*(short *)(actor + 0x35a) != 0 || attached)
			actor_update_object_knowledge(actor_index, *(long *)(actor + 0x360), 0, *(long *)(actor + 0x368), NONE, NONE);
	}
finished:
	actor[0x35e] = attached;
	if (attached)
	{
		actor[0x35c] = 0;
		actor_behavior_queue_request(actor_index, 0x19, 1, 3, 1, NONE, 0);
		actor_behavior_queue_request(actor_index, 0xc, 1, 3, 1, NONE, 0);
	}
}

// Makes a projectile the actor's hazard if it is within its danger radius plus 10, and notes whether the
// actor itself or a friend fired it.
// @retail 0x265050
void actor_consider_projectile_hazard(long actor_index, long prop_ref_index)
{
	byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
	byte *reference = g_prop_references->data + (prop_ref_index & 0xffff) * 0x3c;
	long object_index = *(long *)(reference + 0x20);
	byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
	byte *definition = *(byte **)((byte *)g_tag_instances + (*(long *)object & 0xffff) * 16 + 8);
	if (*(real *)(definition + 0xd0) + 10.0f > *(real *)(reference + 0x28))
	{
		short state = *(short *)(actor + 0x358);
		if (state < 2 || (state == 2 && *(long *)(actor + 0x360) != object_index &&
			*(real *)(actor + 0x394) > *(real *)(reference + 0x28)))
		{
			long owner_index = NONE;
			memset(actor + 0x358, 0, 0x58);
			*(short *)(actor + 0x358) = 2;
			*(long *)(actor + 0x360) = *(long *)(reference + 0x20);
			*(real *)(actor + 0x36c) = *(real *)(definition + 0xd0);
			*(short *)(actor + 0x35a) = 0;
			*(long *)(actor + 0x368) = prop_ref_index;
			if (*(long *)(object + 0xc8) != NONE)
			{
				byte *parent = (byte *)object_try_get(*(long *)(object + 0xc8), NONE);
				if (parent && ((1 << parent[0xaa]) & 3))
				{
					owner_index = *(long *)(object + 0xc8);
					long unit_index = *(long *)(actor + 0x18);
					if (unit_index != NONE && owner_index == unit_index)
						*(short *)(actor + 0x35a) = 2;
					else if (!game_is_team_hostile(*(short *)(actor + 0x24), *(short *)(parent + 0x138)))
						*(short *)(actor + 0x35a) = 1;
				}
			}
			*(long *)(actor + 0x364) = owner_index;
			actor_set_dive_eligibility(actor_index, prop_ref_index);
		}
	}
}

// Notes whether a friendly player in good sight within 3 units looks at the actor. The first time a player
// faces it within 60 degrees, the actor makes a remark (line 0xa3). After that the player is recorded at
// +0x310, with a flag at +0x30c, for as long as they look straight at the actor; the ticks at +0x30e lead to
// more remarks about being stared at. A tracked player with a threat level of 4 or more within 25 units also
// counts as contact with a player for the actor's clump.
// @retail 0x264940
void actor_update_player_gaze(long actor_index, long prop_ref_index)
{
	byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
	byte *reference = g_prop_references->data + (prop_ref_index & 0xffff) * 0x3c;
	byte *prop = g_props->data + (*(long *)(reference + 8) & 0xffff) * 0xc4;
	actor[0x30c] = false;
	if (!prop[0x23] && 3.0f > *(real *)(reference + 0x28) && *(char *)(reference + 0x27) >= 3)
	{
		long object_index = *(long *)(reference + 0x20);
		point3f position;
		object_get_world_position(object_index, &position);
		vector3f facing;
		unit_get_aim_direction(object_index, &facing);
		vector3f direction;
		direction.i = position.x - *(real *)(actor + 0x238);
		direction.j = position.y - *(real *)(actor + 0x23c);
		direction.k = position.z - *(real *)(actor + 0x240);
		if (vector3f_normalize_get_length(&direction) == 0.0f)
			direction = *g_real_math_forward3d;
		short category = (short)prop_classify_facing(&direction, &facing, *(real *)(reference + 0x28));
		if (!prop[0x31])
		{
			if (category <= 2)
			{
				ai_dialogue_request_actor_line(0xa3, actor_index, NULL, object_index, NONE);
				prop[0x31] = true;
				*(short *)(actor + 0x30e) = 0;
			}
		}
		else
		{
			byte *owner = *(byte **)(g_object_headers->data + (*(long *)(reference + 0x20) & 0xffff) * 12 + 8);
			if (*(long *)(owner + 0x13c) != NONE)
			{
				if (category <= 0)
				{
					actor[0x30c] = true;
					*(short *)(actor + 0x310) = ai_player_index_get(*(long *)(owner + 0x13c));
				}
				else
				{
					actor[0x30c] = false;
					*(short *)(actor + 0x310) = NONE;
					*(short *)(actor + 0x30e) = 0;
				}
			}
		}
	}
	long child_index = *(long *)(actor + 0x7c);
	if (child_index != NONE && *(long *)(reference + 0x14) != NONE)
	{
		byte *tracking = g_prop_trackings->data + (*(long *)(reference + 0x14) & 0xffff) * 0x124;
		if (tracking && tracking + 0x70 && *(short *)(tracking + 0x70) >= 4 &&
			25.0f > *(real *)(reference + 0x28))
			clump_record_player_contact(child_index);
	}
}

// Updates what the actor knows of a prop's position, distance, motion and facing, its target score, and
// whether it is a hazard. The state is read from the object only while the actor perceives or detects the
// prop, or with force. For a tracked prop it also sorts the distance (+0x38 of the view: 0 to 4, split at 1,
// 6, 10 and 30 units), the speed (+0x3a: 0 to 3, split at 0.1, 0.5 and 1) and the speed toward the actor
// (+0x3b: 0 to 6, with 3 for neither) into classes. is_approaching is set after 0.2 seconds of coming closer.
// An actor that does not perceive an enemy takes it for a body only 5 seconds after its death, and a note
// that a prop cannot be reached lapses after 5 seconds.
// @retail 0x264330
void __stdcall prop_ref_update_tracking(long actor_index, long prop_ref_index, s_actor_perception_origin *context,
	s_prop_motion_sample *motion, bool force)
{
	byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
	if (!actor[9]) return;
	s_prop_datum *reference = prop_ref_get(prop_ref_index);
	byte *object = *(byte **)(g_object_headers->data + (reference->object_index & 0xffff) * 12 + 8);
	byte *prop = (byte *)prop_get(reference->prop_index);
	byte *unit = NULL;
	s_prop_tracking_view *view = NULL;
	bool update = false;
	long time = g_game_time_globals->game_time;
	if ((1 << object[0xaa]) & 3)
		unit = object;
	if ((reference->state >= 1 && reference->state <= 2) || force ||
		(reference->state >= 1 && reference->detection_level > 0))
		update = true;
	if (reference->state >= 1 && reference->state <= 2)
		reference->type = *(short *)(prop + 2);
	else if (reference->type != *(short *)(prop + 2) && unit && *(short *)(prop + 2) == 6 &&
		(real)(time - *(long *)(unit + 0x2e0)) * g_game_time_globals->rate > 5.0f)
		reference->type = 6;
	s_actor_object_observation *state = NULL;
	if (reference->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(reference->tracking_index);
		state = &tracking->state;
		view = &tracking->view;
	}
	else if (g_ai_prop_types_table[*(short *)(prop + 2)].kind == 1 && g_game_time_globals->game_time > *(long *)(prop + 0x58))
		state = (s_actor_object_observation *)(prop + 0x58);
	if (state && update)
	{
		if (view && prop[0x22] && *(long *)(prop + 0x1c) != NONE)
		{
			byte *other = g_actors->data + (*(long *)(prop + 0x1c) & 0xffff) * 0x888;
			long target = swarm_choose_tracked_creature(*(long *)(other + 0x1c), (s_swarm_observer_context const *)context, reference->object_index);
			if (target != reference->object_index) reference->object_index = target;
		}
		prop_state_update_from_object(state, reference->object_index, reference->recent_event_type, motion);
	}
	s_actor_object_observation *known_state = prop_state_get_from_ref(reference);
	if (view)
	{
		vector3f *direction = (vector3f *)((byte *)view + 0x2c);
		direction->i = known_state->position.x - context->position.x;
		direction->j = known_state->position.y - context->position.y;
		direction->k = known_state->position.z - context->position.z;
		reference->distance = vector3f_normalize_get_length(direction);
		if (reference->distance == 0.0f) *direction = *g_real_math_forward3d;
		if (view->unreachable_time != NONE && view->unreachable_time + real_to_long((real)g_game_time_globals->ticks_per_second * 5.0f) < time)
			prop_mark_unreachable(prop_ref_index, actor_index, false);
	}
	else
	{
		real x = known_state->position.x - context->position.x;
		real y = known_state->position.y - context->position.y;
		real z = known_state->position.z - context->position.z;
		reference->distance = (real)sqrt(z * z + y * y + x * x);
	}
	if (view && update)
	{
		vector3f *direction = (vector3f *)((byte *)view + 0x2c);
		vector3f velocity;
		object_root_read_velocities(reference->object_index, &velocity, NULL);
		real speed = (real)sqrt(velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k);
		byte *fields = (byte *)view;
		if (speed < 0.1f) fields[0x3a] = 0;
		else if (speed < 0.5f) fields[0x3a] = 1;
		else if (speed < 1.0f) fields[0x3a] = 2;
		else fields[0x3a] = 3;
		real approach = 0.0f - (direction->k * velocity.k + direction->j * velocity.j + direction->i * velocity.i);
		if (approach < -1.0f) fields[0x3b] = 0;
		else if (approach < -0.5f) fields[0x3b] = 1;
		else if (approach < -0.1f) fields[0x3b] = 2;
		else if (approach < 0.1f) fields[0x3b] = 3;
		else if (approach < 0.5f) fields[0x3b] = 4;
		else if (approach < 1.0f) fields[0x3b] = 5;
		else fields[0x3b] = 6;
		if (*(char *)(fields + 0x3b) < 4)
		{
			view->is_approaching = false;
			view->approach_ticks = 0;
		}
		else
		{
			++view->approach_ticks;
			if (view->approach_ticks >= real_to_long((real)g_game_time_globals->ticks_per_second * 0.2f))
			{
				view->approach_ticks = g_game_time_globals->ticks_per_second;
				view->is_approaching = true;
			}
		}
		if (reference->distance < 1.0f) fields[0x38] = 0;
		else if (reference->distance < 6.0f) fields[0x38] = 1;
		else if (reference->distance < 10.0f) fields[0x38] = 2;
		else if (reference->distance < 30.0f) fields[0x38] = 3;
		else fields[0x38] = 4;
		vector3f facing;
		if (unit) unit_get_aim_direction(reference->object_index, &facing);
		else facing = *(vector3f *)(object + 0x70);
		view->facing_category = (char)prop_classify_facing(direction, &facing, reference->distance);
	}
	if (known_state->drives_collision_hazard)
	{
		long related_index = actor_resolve_object_prop(known_state->vehicle_index, actor_index, false);
		if (related_index != NONE)
		{
			s_prop_datum *related = prop_ref_get(related_index);
			point3f position;
			object_get_world_position(related->object_index, &position);
			real x = position.x - context->position.x;
			real y = position.y - context->position.y;
			real z = position.z - context->position.z;
			related->distance = (real)sqrt(z * z + y * y + x * x);
			actor_consider_vehicle_hazard(actor_index, related_index);
		}
	}
	else if (unit && (known_state->has_just_died || unit_animation_get_overlay_name(reference->object_index) == 0x500000a))
		actor_consider_unit_hazard(actor_index, prop_ref_index);
	else if (reference->type == 3)
		actor_consider_projectile_hazard(actor_index, prop_ref_index);
	else if (reference->type == 4)
		actor_consider_vehicle_hazard(actor_index, prop_ref_index);
	if (prop[0x25]) actor_update_player_gaze(actor_index, prop_ref_index);
	if (view) *(real *)((byte *)view + 0x3c) = actor_score_target(actor_index, prop_ref_index);
}

int __cdecl prop_tracking_compare_priority(void const *first, void const *second);
void prop_tracking_release(long actor_index, long prop_ref_index);
bool prop_tracking_reclaim_inactive();
void prop_view_initialize(s_prop_tracking_view *view);
struct s_actor_object_sample;
bool swarm_sample_nearest_creature(long perception_index, point3f const *point, s_actor_object_sample *sample);
struct s_object_motion_view;
void prop_sample_object_motion(long object_index, s_object_motion_view *result);
void __stdcall actor_select_tracked_props(long actor_index);
void __stdcall actor_update_tracked_hazard(long actor_index);
void prop_ref_tick_timers(s_prop_datum *node);
bool prop_ref_can_test_perception(s_prop_datum *node);
bool prop_ref_can_be_remembered(s_prop_datum *node);
bool __stdcall actor_notice_prop(long actor_index, long node_index, short type);
void actor_remember_prop(long node_index);
void actor_forget_prop(long node_index, long actor_index);
void prop_announce_allegiance_change(long node_index, long actor_index);
void actor_on_prop_removed(long actor_index, long node_index);
void *actor_get_current_weapon_settings(long actor_index);
real actor_get_prop_notice_increment(long actor_index, long node_index, short type);
void __stdcall prop_ref_update_awareness(long actor_index, long node_index, s_actor_perception_origin *sample, s_prop_motion_sample *motion);
struct s_node_view;
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator);
s_node_view *actor_advance_contact_walk(s_iterator *iterator);

short actor_get_target_threat_level(s_actor_view *actor);

/* The part of the actor's weapon settings, from actor_get_current_weapon_settings, that is used here. */
struct s_prop_update_weapon_view
{
	byte unknown00[0x1c];
	real blind_fire_allowance;
};

// Updates what the actor knows of each of its props. At most one prop gets a full sight check: one whose
// check priority, which rises every time, has reached the highest of the last update. The actor's target
// gains 25 extra. Then each prop moves between its states (see s_prop_datum). An unnoticed one is noticed
// once the progress reaches 1. One that gets out of sight is remembered after a grace of 0.33 seconds if it
// is tracked. The place where a remembered prop was last known counts as checked after 1.5 seconds in view,
// or 10 if the actor fires blindly. The memory runs out faster once the search is complete, and for the
// target only then.
// @retail 0x262ba0
void actor_refresh_sight_and_memory(long actor_index)
{
	s_actor_prop_view *actor = actor_prop_view_get(actor_index);
	short maximum = 1;
	bool updated = false;
	if (actor->is_tracking_update_due)
		actor_select_tracked_props(actor_index);
	actor_update_tracked_hazard(actor_index);
	s_iterator iterator;
	actor_prop_iterator_begin(actor_index, &iterator);
	s_prop_datum *node;
	do
	{
		node = (s_prop_datum *)actor_advance_contact_walk(&iterator);
		if (node)
		{
			bool sampled = false;
			bool full = false;
			short old_state = node->state;
			s_actor_perception_origin sample;
			s_prop_motion_sample motion;
			prop_ref_tick_timers(node);
			if (!updated && node->sight_check_priority >= actor->sight_check_threshold && actor->can_run_sight_check)
			{
				sampled = true;
				full = true;
				node->sight_check_priority = 0;
				updated = true;
			}
			else
			{
				node->sight_check_priority += g_ai_prop_types_table[node->type].sight_priority_increment;
				if (iterator.index == actor->prop_index)
					node->sight_check_priority += 25;
			}
			if (node->sight_check_priority > maximum)
				maximum = node->sight_check_priority;
			if (iterator.index == actor->prop_index)
			{
				node->tracking_priority = 3;
				sampled = true;
			}
			if (sampled)
			{
				prop_sample_object_motion(node->object_index, (s_object_motion_view *)&motion);
				if (actor_get_perception_origin(actor_index, &sample, &motion.position))
				{
					if (full && prop_ref_can_test_perception(node))
						prop_ref_update_awareness(actor_index, iterator.index, &sample, &motion);
				}
				else
					sampled = false;
			}
			real step;
			switch (node->state)
			{
			case 0:
				if (prop_get(node->prop_index)->awareness_state == 1 && g_ai_prop_types_table[node->type].kind == 0)
				{
					actor_notice_prop(actor_index, iterator.index, 0);
					node->notice_progress = 1.0f;
				}
				else if (node->detection_level > 0)
				{
					step = actor_get_prop_notice_increment(actor_index, iterator.index, node->detection_level);
					node->notice_progress += step;
					if (node->notice_progress >= 1.0f)
					{
						actor_notice_prop(actor_index, iterator.index, 0);
						if (node->visual_detection_level < 1 && prop_ref_can_be_remembered(node))
							actor_remember_prop(iterator.index);
						node->notice_progress = 1.0f;
					}
				}
				else
					node->notice_progress = 0.0f;
				break;
			case 4:
				if (!node->visual_detection_level)
				{
					actor_remember_prop(iterator.index);
					node->notice_progress = 0.0f;
				}
				else
				{
					step = actor_get_prop_notice_increment(actor_index, iterator.index, node->detection_level);
					node->notice_progress += step;
					if (node->notice_progress >= 1.0f)
						actor_notice_prop(actor_index, iterator.index, NONE);
				}
				break;
			case 2:
				if (prop_ref_can_be_remembered(node))
				{
					if (node->visual_detection_level > 0)
						actor_notice_prop(actor_index, iterator.index, NONE);
					else
					{
						s_prop_tracking_view *view = NULL;
						if (node->tracking_index != NONE)
						{
							s_prop_tracking *tracking = tracking_get(node->tracking_index);
							if (tracking)
								view = &tracking->view;
						}
						point3f position;
						object_get_world_position(node->object_index, &position);
						if (view && view->lost_sight_grace_ticks)
						{
							point3f const *known = &prop_state_get_from_ref(node)->position;
							real dx = known->x - position.x;
							real dy = known->y - position.y;
							if (dx * dx + dy * dy > 1.0f)
								actor_remember_prop(iterator.index);
						}
						else
							actor_remember_prop(iterator.index);
					}
				}
				else
				{
					actor_on_prop_removed(actor_index, iterator.index);
					actor_forget_prop(iterator.index, actor_index);
				}
				break;
			case 1:
				if (!node->visual_detection_level && prop_ref_can_test_perception(node))
				{
					if (prop_ref_can_be_remembered(node))
					{
						s_prop_tracking_view *view = prop_view_get_from_node((s_prop_node *)node);
						node->state = 2;
						if (view)
							view->lost_sight_grace_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * 0.33f);
					}
					else
						actor_forget_prop(iterator.index, actor_index);
				}
				break;
			case 3:
				if (prop_ref_can_be_remembered(node))
				{
					s_prop_tracking_view *view = prop_view_get_by_index(iterator.index);
					if (view && !view->is_last_position_checked)
					{
						real limit = 1.5f;
						s_prop_update_weapon_view *properties = (s_prop_update_weapon_view *)actor_get_current_weapon_settings(actor_index);
						if (properties && properties->blind_fire_allowance > 0.0f)
							limit = 10.0f;
						if (view->last_position_detection >= 2)
						{
							view->position_check_ticks++;
							if (view->position_check_ticks * g_game_time_globals->rate >= limit)
								view->is_last_position_checked = true;
						}
						else
							view->position_check_ticks = 0;
					}
					if (node->visual_detection_level > 0)
					{
						node->state = 4;
						node->notice_progress = 0.0f;
					}
					else if (view)
					{
						view->memory_remaining_ticks -= iterator.index == actor->prop_index ? (view->is_search_complete ? 2 : 0) : (view->is_search_complete ? 3 : 1);
						if (view->memory_remaining_ticks < 0)
						{
							actor_on_prop_removed(actor_index, iterator.index);
							actor_forget_prop(iterator.index, actor_index);
						}
					}
				}
				else
				{
					actor_on_prop_removed(actor_index, iterator.index);
					actor_forget_prop(iterator.index, actor_index);
				}
				break;
			}
			if (old_state != node->state)
			{
				s_prop_tracking_view *view = prop_view_get_from_node((s_prop_node *)node);
				if (view)
					view->target_score = actor_score_target(actor_index, iterator.index);
			}
			if (sampled)
				prop_ref_update_tracking(actor_index, iterator.index, &sample, &motion, false);
			if (prop_state_get_by_index(iterator.index)->has_perception_update && node->state >= 1)
				prop_announce_allegiance_change(iterator.index, actor_index);
		}
	}
	while (node);
	if (actor_get_target_threat_level((s_actor_view *)actor) >= 5)
		actor->has_detected_threat = true;
	if (actor_get_target_threat_level((s_actor_view *)actor) >= 6)
		actor->lost_contact_ticks = 0;
	else if (actor->lost_contact_ticks != NONE)
		actor->lost_contact_ticks++;
	actor->sight_check_threshold = maximum;
}

/* A prop_ref that asks for one of the actor's eight trackings. */
struct s_tracking_candidate
{
	long index;
	short priority;
};

void prop_state_initialize(s_actor_object_observation *state);

/* The walk over an actor's props: actor_prop_iterator_begin starts it, actor_advance_contact_walk returns the
   next prop_ref, or NULL at the end. */
struct s_node_view;
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator);
s_node_view *actor_advance_contact_walk(s_iterator *iterator);

// Gives the actor's eight trackings to the props of the highest priority, out of at most 50 that it perceives
// or remembers and whose type needs a tracking. Each object counts once. Props that lose their place are
// forgotten. When no tracking is free, inactive actors are made to give up some of theirs, once per call.
// @retail 0x263210
void __stdcall actor_select_tracked_props(long actor_index)
{
	s_iterator iterator;
	actor_prop_iterator_begin(actor_index, &iterator);
	short count = 0;
	short active_count = 0;
	short current = 0;
	bool reclaimed = false;
	s_tracking_candidate candidates[50];
	s_prop_motion_sample motion;
	s_actor_perception_origin sample;
	s_actor_prop_view *actor = actor_prop_view_get(actor_index);
	++g_object_masks_storage.stamp;
	g_object_masks_storage.active = true;
	long *tracked = actor->tracked_prop_indices;
	long slots_remaining = 8;
	do
	{
		long index = *tracked;
		if (index != NONE)
		{
			s_prop_datum *reference = (s_prop_datum *)datum_get_inlined(g_prop_references, index);
			if (reference && reference->tracking_index != NONE)
			{
				long absolute_index = reference->object_index & 0xffff;
				if (g_object_masks_storage.marks[absolute_index] != g_object_masks_storage.stamp)
					g_object_masks_storage.marks[absolute_index] = g_object_masks_storage.stamp;
				short priority = *(short *)((byte *)prop_get(reference->prop_index) + 0xc);
				reference->tracking_priority = priority;
				if (priority > 0 && g_ai_prop_types_table[reference->type].tracking_mode == 2)
				{
					candidates[count].index = index;
					candidates[count].priority = priority;
					count++;
				}
				else
					prop_tracking_release(actor_index, index);
			}
			else
				*tracked = NONE;
		}
		tracked++;
	}
	while (--slots_remaining);
	s_prop_datum *reference;
	while ((reference = (s_prop_datum *)actor_advance_contact_walk(&iterator)) != NULL)
	{
		if (reference->state >= 1)
		{
			long absolute_index = reference->object_index & 0xffff;
			if (g_object_masks_storage.marks[absolute_index] != g_object_masks_storage.stamp)
			{
				g_object_masks_storage.marks[absolute_index] = g_object_masks_storage.stamp;
				short priority = *(short *)((byte *)prop_get(reference->prop_index) + 0xc);
				reference->tracking_priority = priority;
				if (g_ai_prop_types_table[reference->type].tracking_mode == 2 && count < 50)
				{
					candidates[count].index = iterator.index;
					candidates[count].priority = priority;
					count++;
				}
			}
		}
	}
	g_object_masks_storage.active = false;
	if (count > 8)
		qsort(candidates, count, sizeof(s_tracking_candidate), prop_tracking_compare_priority);
	while (active_count < 8 && current < count)
	{
		long index = candidates[current].index;
		s_prop_datum *reference = prop_ref_get(index);
		if (reference->tracking_index == NONE)
		{
			reference->tracking_index = record_pool_allocate(g_prop_trackings);
			if (reference->tracking_index == NONE && !reclaimed)
			{
				if (prop_tracking_reclaim_inactive())
					reference->tracking_index = record_pool_allocate(g_prop_trackings);
				reclaimed = true;
			}
			if (reference->tracking_index != NONE)
			{
				s_prop_tracking *tracking = tracking_get(reference->tracking_index);
				prop_state_initialize(&tracking->state);
				prop_view_initialize(&tracking->view);
				prop_sample_object_motion(reference->object_index, (s_object_motion_view *)&motion);
				byte *actor_record = g_actors->data + (actor_index & 0xffff) * 0x888;
				bool sampled = true;
				if (actor_record[7] && *(long *)(actor_record + 0x1c) != NONE)
					sampled = swarm_sample_nearest_creature(*(long *)(actor_record + 0x1c), &motion.position, (s_actor_object_sample *)&sample);
				else
					memcpy(&sample, actor_record + 0x22c, sizeof(sample));
				if (sampled)
				{
					prop_ref_update_tracking(actor_index, index, &sample, &motion, false);
				}
			}
		}
		if (reference->tracking_index != NONE)
			actor->tracked_prop_indices[active_count++] = index;
		current++;
	}
	for (; active_count < 8; active_count++)
		actor->tracked_prop_indices[active_count] = NONE;
	for (; current < count; current++)
	{
		long index = candidates[current].index;
		if (prop_ref_get(index)->tracking_index != NONE)
			actor_forget_prop(index, actor_index);
	}
}

long object_get_controlling_parent(long object_index);
short __stdcall ai_rate_line_of_sight(short source_cell, point3f const *source, point3f const *target,
	short target_cell, long object_index, long mode, bool narrow, bool attached, bool alternate,
	long *hit_object);
short prop_rate_visibility(long actor_index, long prop_ref_index, bool player, short sight,
	void *point, byte *sample, long reported);
short prop_rate_audibility(long actor_index, long object_index, short type, void *sample,
	void *point, s_location const *location, short sight);
short prop_ref_get_event_priority(long prop_ref_index);
short actor_rate_visual_detection(point3f const *origin, long actor_index, point3f const *point, point3f const *endpoint, char posture, short mode, bool use_facing, bool *out_of_range);
void path_find_root_ground_point(long object_index, long *location_index, s_location_view *location);
real actor_score_prop_interest(long actor_index, long prop_ref_index);

// Checks how well the actor perceives a prop now: the line of sight, how well it sees and hears it, and when
// it last did. A mounted weapon (behavior class 15) takes over what the actor that drives its vehicle
// perceives. An actor of a blind squad, in activity mode 1 or with suppressed perception perceives nothing,
// and an ignored prop is not perceived either. For a remembered prop the place where it was last known is
// rated too. An already noticed prop is always detected at level 2 or more once it is detected at all. The
// repeated expressions and the unread out_of_range are there to match the original's code.
// @retail 0x264b50
void __stdcall prop_ref_update_awareness(long actor_index, long prop_ref_index, s_actor_perception_origin *sample, s_prop_motion_sample *motion)
{
	byte *actor = (byte *)actor_get(actor_index);
	if (!actor[9])
		return;
	byte *squad;
	if (*(long *)(actor + 0x30) == NONE)
		squad = NULL;
	else
		squad = g_squads->data + (*(long *)(actor + 0x30) & 0xffff) * 0x98;
	s_prop_datum *reference = prop_ref_get(prop_ref_index);
	s_prop_tracking_view *view = NULL;
	if (reference->tracking_index != NONE)
	{
		s_prop_tracking *tracking = tracking_get(reference->tracking_index);
		if (tracking)
			view = &tracking->view;
	}
	s_ai_prop *prop = prop_get(reference->prop_index);
	byte *object = *(byte **)(g_object_headers->data + (reference->object_index & 0xffff) * 12 + 8);
	long time = g_game_time_globals->game_time;
	byte *unit = NULL;
	bool suppressed = (squad && (squad[2] & 1)) || *(short *)(actor + 0x84) == 1 || actor[0x228];
	bool current = *(long *)(actor + 0x338) == prop_ref_index;
	if (object[0xaa] == 0)
		unit = object;
	if (*(short *)(actor + 4) == 15 && *(long *)(actor + 0x26c) != NONE)
	{
		byte *parent = *(byte **)(g_object_headers->data + (*(long *)(actor + 0x26c) & 0xffff) * 12 + 8);
		long other_unit = *(long *)(parent + 0x248);
		long other_index = NONE;
		if (other_unit != NONE && other_unit != *(long *)(actor + 0x18))
		{
			byte *other = *(byte **)(g_object_headers->data + (other_unit & 0xffff) * 12 + 8);
			if (*(long *)(other + 0x12c) != NONE)
				other_index = actor_resolve_object_prop(reference->object_index, *(long *)(other + 0x12c), false);
		}
		if (other_index != NONE)
		{
			s_prop_datum *other_reference = prop_ref_get(other_index);
			s_prop_tracking_view *other_view = prop_view_get_from_node((s_prop_node *)other_reference);
			reference->detection_level = other_reference->detection_level;
			reference->visual_detection_level = other_reference->visual_detection_level;
			if (view)
			{
				if (other_view)
				{
					view->visibility = other_view->visibility;
					*(short *)((byte *)view + 2) = *(short *)((byte *)other_view + 2);
					*(short *)((byte *)view + 4) = *(short *)((byte *)other_view + 4);
					view->last_position_detection = other_view->last_position_detection;
					view->last_position_visibility = other_view->last_position_visibility;
				}
				else
				{
					view->visibility = 4;
					view->last_position_visibility = 4;
					*(short *)((byte *)view + 4) = 0;
					*(short *)((byte *)view + 2) = 0;
					view->last_position_detection = 0;
				}
			}
		}
		else
		{
			reference->visual_detection_level = 0;
			reference->detection_level = 0;
			if (view)
			{
				view->visibility = 4;
				view->last_position_visibility = 4;
				*(short *)((byte *)view + 4) = 0;
				*(short *)((byte *)view + 2) = 0;
				view->last_position_detection = 0;
			}
		}
	}
	else
	{
		long root;
		if (unit && *(long *)(unit + 0x14) != NONE)
			root = object_get_controlling_parent(*(long *)(unit + 0x14));
		else
			root = object_get_controlling_parent(reference->object_index);
		short sight = ai_rate_line_of_sight(*(short *)((byte *)sample + 0x28), (point3f const *)sample,
			&motion->sight_point, *(short *)((byte *)motion + 0x28), root, prop->is_player_controlled && prop->is_hostile ? 2 : 0, false, *(long *)(actor + 0x26c) != NONE, !current,
			current ? (long *)(actor + 0x348) : NULL);
		if (*(long *)(actor + 0x7c) != NONE && prop->is_player_controlled && 25.0f > reference->distance &&
			(sight == 0 || sight == 1))
			clump_record_player_contact(*(long *)(actor + 0x7c));
		if (view)
			view->visibility = (short)sight;
		if (!prop->is_ignored[0] && !suppressed)
		{
			bool out_of_range;
			short priority = (short)prop_rate_visibility(actor_index, prop_ref_index, prop->is_player_controlled, sight,
				sample, (byte *)motion, (long)&out_of_range);
			if (reference->state >= 3 && view)
			{
				s_actor_object_observation *state = prop_state_get_from_ref(reference);
				if (!view->is_last_position_checked)
				{
					short other_sight = ai_rate_line_of_sight(*(short *)((byte *)sample + 0x28),
						(point3f const *)sample, (point3f const *)((byte *)state + 0x30),
						*(short *)((byte *)state + 0x2c), root, prop->is_player_controlled && prop->is_hostile ? 2 : 0, false, *(long *)(actor + 0x26c) != NONE, !current,
						current ? (long *)(actor + 0x348) : NULL);
					view->last_position_visibility = (short)other_sight;
					view->last_position_detection = actor_rate_visual_detection((point3f const *)sample, actor_index, (point3f const *)((byte *)state + 0x30), NULL, 2, (short)other_sight, true, NULL);
				}
				else
				{
					view->last_position_detection = 3;
					if (current)
						*(long *)(actor + 0x348) = NONE;
				}
			}
			short object_priority = prop_rate_audibility(actor_index, reference->object_index, reference->recent_event_type,
				sample, &motion->position, &motion->location, sight);
			short extra_priority = prop_ref_get_event_priority(prop_ref_index);
			reference->visual_detection_level = (char)priority;
			if (view)
			{
				*(short *)((byte *)view + 2) = (short)object_priority;
				*(short *)((byte *)view + 4) = (short)extra_priority;
			}
			reference->detection_level = (char)MAX(priority, MAX(object_priority, extra_priority));
			if (reference->detection_level == 1 && reference->state >= 1)
				reference->detection_level = 2;
		}
		else
		{
			reference->visual_detection_level = 0;
			reference->detection_level = 0;
			if (view)
			{
				*(short *)((byte *)view + 4) = 0;
				*(short *)((byte *)view + 2) = 0;
			}
		}
	}
	if (view)
	{
		if (reference->detection_level >= 2)
			*(long *)((byte *)view + 0xc) = time;
		if (reference->visual_detection_level > 0)
		{
			path_find_root_ground_point(reference->object_index, NULL, (s_location_view *)((byte *)view + 0x18));
			view->last_seen_time = time;
		}
		*(real *)((byte *)view + 0x3c) = actor_score_target(actor_index, prop_ref_index);
		*(real *)((byte *)view + 0x40) = actor_score_prop_interest(actor_index, prop_ref_index);
	}
	prop_state_get_from_ref(reference)->has_perception_update = 1;
}

long character_vitality_settings_get(long index);

// Makes a unit the actor's hazard, and returns whether it did. prop_ref_update_tracking asks for this when
// the unit has just died or strikes in melee. The danger radius comes from the vitality settings of the
// actor's own character, and the unit has to be within that plus 10. The prop_ref of the hazard is left at 0,
// so actor_update_tracked_hazard drops the hazard at its next update.
// @retail 0x265550
bool __stdcall actor_consider_unit_hazard(long actor_index, long prop_ref_index)
{
 byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
 byte *reference = g_prop_references->data + (prop_ref_index & 0xffff) * 0x3c;
 bool result = false;
 real range = 0.0f;
 byte *definition = (byte *)character_vitality_settings_get(*(long *)(actor + 0x54));
 if (definition)
  range = *(real *)(definition + 0x64);
 if ((double)range > 0.0 && *(short *)(reference + 0x24) >= 1 && range + 10.0f > *(real *)(reference + 0x28))
 {
  short state = *(short *)(actor + 0x358);
  if (state < 1 || (state == 1 && *(long *)(actor + 0x360) != *(long *)(reference + 0x20) &&
   *(real *)(actor + 0x394) > *(real *)(reference + 0x28)))
  {
   byte *prop = g_props->data + (*(long *)(reference + 8) & 0xffff) * 0xc4;
   memset(actor + 0x358, 0, 0x58);
   *(short *)(actor + 0x358) = 1;
   *(long *)(actor + 0x360) = *(long *)(reference + 0x20);
   *(real *)(actor + 0x36c) = range;
   *(short *)(actor + 0x35a) = !prop[0x23];
   actor_set_dive_eligibility(actor_index, prop_ref_index);
   result = true;
  }

 }
 return result;
}

bool object_has_pending_region_damage(long object_index, short *output_index);

// Makes a vehicle the actor's hazard, and returns whether it did. A destroyed vehicle without a driver
// counts, with a danger radius of 3.5, while a damage response is pending in it and it is within 13.5 units.
// Any other vehicle must be of a kind that is marked as a hazard (vehicle_is_ai_collision_hazard), move
// faster than 1 and be within its radius plus 10. An actor in a vehicle ignores vehicles whose value at
// +0x244 of the definition is not above its own vehicle's. The references to locals are there to match the
// original's code.
// @retail 0x265290
bool __stdcall actor_consider_vehicle_hazard(long actor_index, long prop_ref_index)
{
 byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
 byte *reference = g_prop_references->data + (prop_ref_index & 0xffff) * 0x3c;
 long object_index = *(long *)(reference + 0x20);
 byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
 byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
 bool result = false;
 bool const *result_reference = &result;
 if (*(long *)(object + 0x248) == NONE && 13.5f > *(real *)(reference + 0x28))
 {
  short state = *(short *)(actor + 0x358);
  if (state < 4 || (state == 4 && *(long *)(actor + 0x360) != object_index &&
   *(real *)(actor + 0x394) > *(real *)(reference + 0x28)))
  {
   result = object_has_pending_region_damage(object_index, NULL);
   if (*result_reference)
   {
    memset(actor + 0x358, 0, 0x58);
    *(short *)(actor + 0x358) = 4;
    *(long *)(actor + 0x360) = *(long *)(reference + 0x20);
    *(real *)(actor + 0x36c) = 3.5f;
    *(short *)(actor + 0x35a) = 0;
    *(long *)(actor + 0x368) = prop_ref_index;
    *(long *)(actor + 0x364) = NONE;
    actor_set_dive_eligibility(actor_index, prop_ref_index);
    goto done;
   }
  }
 }
 long other_index = *(long *)(actor + 0x26c);
 if (other_index != NONE)
 {
  byte *other = *(byte **)(g_object_headers->data + (other_index & 0xffff) * 12 + 8);
  byte *other_definition = g_tag_instances[*(long *)other & 0xffff].bytes;
  bool lower = *(short *)(other_definition + 0x244) < *(short *)(definition + 0x244);
  bool const *lower_reference = &lower;
  if (!*lower_reference)
   goto done;
 }
 if ((bool)(((dword)*(dword *)(definition + 0x1ec) >> 7) & 1))
 {
  vector3f *velocity = (vector3f *)(object + 0x88);
  if (velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k > 1.0f &&
   *(real *)(definition + 4) + 10.0f > *(real *)(reference + 0x28))
  {
   short state = *(short *)(actor + 0x358);
   if (state < 3 || (state == 3 && *(long *)(actor + 0x360) != *(long *)(reference + 0x20) &&
    *(real *)(actor + 0x394) > *(real *)(reference + 0x28)))
   {
    memset(actor + 0x358, 0, 0x58);
    *(short *)(actor + 0x358) = 3;
    *(long *)(actor + 0x360) = *(long *)(reference + 0x20);
    dword const &range = *(dword *)(definition + 4);
    *(long *)(actor + 0x364) = *(long *)(object + 0x248);
    *(dword *)(actor + 0x36c) = range;
    *(short *)(actor + 0x35a) = 0;
    *(long *)(actor + 0x368) = prop_ref_index;
    long owner = *(long *)(actor + 0x364);
    if (owner != NONE)
    {
     byte *unit = *(byte **)(g_object_headers->data + (owner & 0xffff) * 12 + 8);
     if (!game_is_team_hostile(*(short *)(actor + 0x24), *(short *)(unit + 0x138)))
      *(short *)(actor + 0x35a) = 1;
    }
    actor_set_dive_eligibility(actor_index, prop_ref_index);
    result = true;
   }
  }
 }
done:
 return *result_reference;
}
