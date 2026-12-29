/* The scenario places flocks of creatures in each section of the level (BSP). Members steer together,
   turn away from the edges of their volume and scatter around disturbances.
   Start with s_scenario_flock for the definition, s_flock for the live group and s_flock_member for
   one creature's steering and links. Flocks and swarms share ai_update_wander_direction. */

#ifndef SCENARIO_FLOCKS_H
#define SCENARIO_FLOCKS_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "layout_checks.h"
#include "tag_links.h"
#include "trigger_volumes.h"

/* A live flock in g_ai_flock_pool. A cluster is a region of the level that the game can activate as a unit.
   The bits of active_spawn_mask mark spawn points in active clusters, in the order of the definition's
   sources. The bits of nearby_player_mask follow iteration order, including players without units.
   disturbance_scale multiplies the radius and force of avoidance. It is 1 for the death of a member and
   2 for an event such as an explosion. */
struct s_flock
{
	short salt;
	short definition_index;
	long first_member_index;
	short member_count;
	short spawn_delay_ticks;
	bool has_activity;
	byte unknown0d;
	bool can_spawn;
	byte unknown0f;
	/* Spawning and avoidance test the signed masks. Bit 15 makes either test fail. */
	union { word active_spawn_mask; short signed_active_spawn_mask; };
	union { word nearby_player_mask; short signed_nearby_player_mask; };
	point3f disturbance_position;
	real disturbance_scale;
	short disturbance_ticks;
	byte unknown26[0x28 - 0x26];
};

CHECK_SIZE(s_flock, 0x28);
CHECK_OFFSET(s_flock, active_spawn_mask, 0x10);
CHECK_OFFSET(s_flock, nearby_player_mask, 0x12);

// A place where members appear. axis_spread is the maximum displacement either way along each randomized axis.
struct s_flock_spawn_point
{
	point3f position;
	real yaw;
	byte unknown10[4];
	real axis_spread;
	real weight;
};

CHECK_SIZE(s_flock_spawn_point, 0x1c);

/* A place that members head for. A member is marked for deletion when its distance from the
   destination is positive and less than arrival_radius. A nonpositive radius defaults to one world unit. */
struct s_flock_destination
{
	point3f position;
	real arrival_radius;
};

/* A flock as the scenario defines it. Distances are in world units, neighbor_half_angle in radians and
   wander times in seconds. spawn_rate is in members per second. In flags, bit 0 clamps members to the trigger
   volume along the axes tested. Ground creatures skip the volume's up axis. Bit 1 disables spawning at creation. */
struct s_scenario_flock
{
	short bsp_index;
	byte unknown02[2];
	short trigger_volume_index;
	byte flags;
	byte unknown07;
	real boundary_distance;
	long source_count;
	s_flock_spawn_point *sources;
	long destination_count;
	s_flock_destination *destinations;
	real spawn_rate;
	real minimum_scale;
	real maximum_scale;
	s_tag_reference creature;
	byte unknown30[2];
	short maximum_member_count;
	real neighbor_radius;
	real separation_radius;
	real forward_weight;
	real alignment_weight;
	real separation_weight;
	real leveling_weight;
	real destination_weight;
	real neighbor_half_angle;
	real minimum_speed;
	real maximum_speed;
	real cohesion_weight;
	real cohesion_start_distance;
	real full_cohesion_distance;
	real movement_threshold;
	real proximity_radius;
	real avoidance_weight;
	real wander_magnitude;
	real minimum_wander_time;
	real maximum_wander_time;
	long name_id; /* String ID used by the flock script commands. */
};

CHECK_SIZE(s_scenario_flock, 0x84);
CHECK_OFFSET(s_scenario_flock, source_count, 0xc);
CHECK_OFFSET(s_scenario_flock, sources, 0x10);
CHECK_OFFSET(s_scenario_flock, destinations, 0x18);
CHECK_OFFSET(s_scenario_flock, creature.tag_index, 0x2c);
CHECK_OFFSET(s_scenario_flock, maximum_member_count, 0x32);
CHECK_OFFSET(s_scenario_flock, minimum_speed, 0x54);
CHECK_OFFSET(s_scenario_flock, proximity_radius, 0x6c);
CHECK_OFFSET(s_scenario_flock, name_id, 0x80);

enum { k_flock_volume_axis_count = 3 };

/* A short view of the scenario (s_loaded_scenario in globals.h): its blocks of trigger volumes and flock
   definitions. */
struct s_scenario_flocks_view
{
	byte unknown000[0x108];
	long trigger_volume_count;
	s_scenario_trigger_volume *trigger_volumes;
	byte unknown110[0x350 - 0x110];
	long flock_count;
	s_scenario_flock *flocks;
};

CHECK_OFFSET(s_scenario_flocks_view, flocks, 0x354);

/* A random direction that ai_update_wander_direction blends from previous to current. Times are in ticks. */
struct s_ai_wander_state
{
	short duration;
	short elapsed;
	vector3f current;
	vector3f previous;
};

/* The creature keeps its links and steering state in its flock controller. */
struct s_flock_member
{
	long flock_index; /* NONE after removal. */
	short destination_index; /* NONE if the creature has no destination. */
	byte unknown06[2];
	long next_object_index; /* NONE at the end of the flock's list. */
	bool is_pending_deletion; /* The next member update requests deletion. */
	bool is_moving; /* A moving member needs 70 percent of the usual steering strength to keep moving. */
	bool can_steer; /* Set while the creature is active. */
	byte unknown0f;
	short inactive_ticks;
	/* Spawning sets both to NONE. Nothing reads them. */
	short unused12;
	long unused14;
	s_ai_wander_state wander_state;
};
CHECK_SIZE(s_flock_member, 0x34);
CHECK_OFFSET(s_flock_member, can_steer, 0xe);
CHECK_OFFSET(s_flock_member, wander_state, 0x18);

/* The controller fields of s_creature_datum, the record of a live creature, used by the flock update. */
struct s_flock_object
{
	enum { _creature_controller_flock = 1 };

	byte unknown000[0x134];
	long controller_type; /* 0 for a swarm, 1 for a flock, NONE without a controller. */
	short ai_size; /* Bytes of controller data. */
	short flock_member_offset; /* Bytes from the start of the creature. */
};

/* The object pool slot for a creature, viewed as an s_flock_object. */
struct s_flock_object_header
{
	short identifier;
	byte flags;
	byte type;
	short cluster_index; /* NONE outside the structure. */
	byte unknown06[2];
	s_flock_object *object;
};
CHECK_SIZE(s_flock_object_header, 0xc);
CHECK_OFFSET(s_flock_object_header, flags, 2);

/* A walk through a flock's list of members. It saves the next object before the caller can remove the current one.
   NONE ends the list. */
struct s_flock_member_iterator
{
	long next_object_index;
	long object_index;
};

/* Returns the flock data inside the creature, or NULL for a creature with another controller. */
inline s_flock_member *flock_object_get_member(s_flock_object *object)
{
	s_flock_member *member;
	if (object->controller_type == s_flock_object::_creature_controller_flock)
		member = (s_flock_member *)((byte *)object + object->flock_member_offset);
	else
		member = NULL;
	return member;
}

/* Returns the next member, records its object index and saves the next link. Returns NULL at the end.
   An object without a membership record ends the walk after that object.
   This copies flock_member_iterator_next for callers where the original has it inline. */
PRIVATE __forceinline s_flock_object *flock_member_iterator_next_inlined(s_flock_member_iterator *iterator)
{
	long current_index = iterator->next_object_index;
	s_flock_object *member_object = NULL;
	iterator->object_index = current_index;
	if (current_index != NONE)
	{
		member_object = ((s_flock_object_header *)g_object_headers->data)
			[current_index & k_record_pool_index_mask].object;
		s_flock_member *membership = flock_object_get_member(member_object);
		iterator->next_object_index = membership ? membership->next_object_index : NONE;
	}
	return member_object;
}

/* Returns the dot product of two vectors. Both flock_compute_boundary_steering and flock_member_update_steering
   sum the components in k, j, i order to match the original code. */
PRIVATE __forceinline real vector3d_dot_product_zyx(vector3f const *left, vector3f const *right)
{
	real product = left->k * right->k;
	product += left->j * right->j;
	product += left->i * right->i;
	return product;
}

/* Adds the object at the head of the flock's list and returns true. Returns false if the object has no
   flock controller. */
bool __fastcall flock_add_member(long flock_index, long object_index);

/* Removes a dead member. If no disturbance is active, the flock avoids its position for three seconds. */
void __fastcall flock_on_member_death(long object_index);

/* Removes a deleted object from its flock if it still belongs to one. */
void __fastcall flock_on_object_deleted(long object_index);

/* Deletes a flock and requests deletion of its members, whose links to the flock are cleared first. */
void __fastcall flock_destroy_with_members(long flock_index);

/* Creates a flock from a scenario definition and returns true.
   Returns false for a bad index, a missing creature tag or a full flock pool.
   A definition that disables spawning still creates a flock. */
bool __fastcall flock_create_from_definition(long definition_index);

/* Tries every definition in the loaded BSP, continuing if one fails to create a flock. */
void __fastcall flock_create_for_current_bsp(void);

/* Combines the inward pushes from nearby faces into their direction and the strongest push (0 to 3).
   horizontal_only omits the volume's up axis. If the definition clamps the point, moved reports a correction.
   Without a usable volume the direction and strength are zero and moved is false. */
void __fastcall flock_compute_boundary_steering(
	s_scenario_flock const *definition, point3f *point, real *strength, vector3f *direction,
	bool horizontal_only, bool *moved);

/* Finds a flock definition in the scenario by name and returns its index, or NONE. */
short __fastcall flock_definition_find(long name_id);

/* Makes nearby active flocks avoid an event such as an explosion for three seconds.
   The event replaces any previous disturbance if it lies inside the box formed by extending each
   face of the flock volume outward by the proximity radius plus one world unit.
   A nonpositive radius defaults to three world units.
   Ignores inactive flocks and does nothing while AI is inactive. */
void __fastcall flock_on_nearby_event(point3f const *point);

/* Advances a random wander by one tick and writes its blended direction. Each new component ranges
   from -component_limit to component_limit, with zero vertical motion for planar wander.
   The two time limits are in seconds. */
void __fastcall ai_update_wander_direction(
	s_ai_wander_state *state, bool planar, real component_limit, real minimum_time, real maximum_time,
	vector3f *result);

#endif
