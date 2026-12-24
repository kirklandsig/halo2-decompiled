/* ACTOR_PATH_MOVEMENT.H: the actor (0x888 bytes, g_actors) as the movement code of
   0x1f0000..0x1fffff sees it. slot_handler.h's s_actor_view is the
   slot handlers' view of the same element; the two are not folded together
   yet because they disagree at two places: path[3] (0x59c..0x5b8) here covers
   s_actor_view's unknown5ac..unknown5b6, and unknown6fe here lies inside
   s_actor_view's dword unknown6fc. Elsewhere their offsets agree. */

#ifndef ACTOR_PATH_MOVEMENT_H
#define ACTOR_PATH_MOVEMENT_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "path_point_positions.h"
#include "path.h"

/* a point of the actor's path (0x1c bytes, from +0x548) */
struct s_actor_path_point
{
	s_path_node_position node;
	byte unknown10[0x1c - 0x10];
};

struct s_actor_moving
{
	byte unknown000[0x7];
	bool is_swarm;
	byte unknown008[0x18 - 0x8];
	long unit_index;
	byte unknown01c[0x40 - 0x1c];
	bool can_update_path;
	byte unknown041[0x54 - 0x41];
	long tag_index;
	byte unknown058[0x86 - 0x58];
	short alert_state;
	byte unknown088[0x227 - 0x88];
	bool has_reached_firing_position;
	byte unknown228;
	bool is_flying;
	byte unknown22a[0x238 - 0x22a];
	point3f position;
	byte unknown244[0x264 - 0x244];
	bool is_airborne;
	byte unknown265;
	bool is_driver;
	byte unknown267;
	bool is_gunner;
	byte unknown269[0x26c - 0x269];
	long vehicle_index;
	byte unknown270[0x274 - 0x270];
	long weapon_holder_index;
	byte unknown278[0x27c - 0x278];
	s_path_point location;
	long sector_index;
	vector3f forward;
	byte unknown29c[0x300 - 0x29c];
	long transition_object_index;
	short transition_memory_ticks;
	byte unknown306[0x328 - 0x306];
	short threat_level;
	byte unknown32a[0x338 - 0x32a];
	long prop_index;
	byte unknown33c[0x350 - 0x33c];
	long low_threat_ticks;
	byte unknown354[0x3e4 - 0x354];
	byte can_cross_broken_surfaces;
	byte unknown3e5[0x484 - 0x3e5];
	bool unknown484;
	bool unknown485;
	byte unknown486[0x48b - 0x486];
	bool is_fire_forced;
	byte unknown48c[0x4ac - 0x48c];
	short goal_type;
	bool can_pass_through;
	byte unknown4af[0x4b8 - 0x4af];
	union
	{
		s_path_node_position unknown4b8;
		s_reference unknown4b8_reference;
	};
	byte unknown4c8[0x4cc - 0x4c8];
	real arrival_radius_override;
	byte unknown4d0[0x4e8 - 0x4d0];
	bool is_cover_goal;
	byte unknown4e9[0x4ec - 0x4e9];
	s_path_node_position destination;
	byte unknown4fc[0x504 - 0x4fc];
	short route_status;
	bool has_attempted_path_search;
	byte unknown507[0x50c - 0x507];
	bool has_valid_path;
	byte unknown50d[0x528 - 0x50d];
	s_path_node_position path_start;
	bool is_path_complete;
	char path_count;
	char path_index;
	byte unknown53b[0x548 - 0x53b];
	s_actor_path_point path[4];
	byte unknown5b8[0x5d0 - 0x5b8];
	bool is_moving;
	byte unknown5d1;
	bool has_reached_waypoint;
	byte unknown5d3[0x5d8 - 0x5d3];
	bool is_stuck;
	byte unknown5d9[0x5ec - 0x5d9];
	vector3f steering_vector;
	byte unknown5f8[0x605 - 0x5f8];
	bool has_movement_override;
	byte unknown606[0x608 - 0x606];
	plane3f movement_plane;
	real movement_distance_limit;
	short movement_override_ticks;
	short movement_pause_ticks;
	byte unknown620[0x622 - 0x620];
	bool has_jump_velocity;
	byte unknown623;
	real jump_direction_x;
	real jump_direction_y;
	real horizontal_jump_speed;
	real vertical_jump_speed;
	long perch_expiration_time;
	s_path_node_position perch_target;
	vector3f perch_normal;
	byte unknown654[0x6c0 - 0x654];
	bool unknown6c0;
	byte unknown6c1[0x6d1 - 0x6c1];
	bool can_look_freely;
	byte unknown6d2[0x6fe - 0x6d2];
	short firing_state;
	short firing_state_ticks;
	byte unknown702[0x722 - 0x702];
	short target_type;
	long target_prop_ref_index;
	byte unknown728[0x858 - 0x728];
	long unknown858;
	byte unknown85c[0x888 - 0x85c];
};

inline s_actor_moving *actor_moving_get(long actor_index)
{
	return (s_actor_moving *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_moving));
}

/* the objects: g_object_headers holds 12 byte headers with the object at +8 */
struct s_moving_object_header
{
	short salt;
	byte flags;
	byte type;
	byte unknown04[4];
	byte *object;
};

struct s_moving_object
{
	long tag_index;
	byte unknown004[0x88 - 0x4];
	vector3f velocity;
};

inline s_moving_object *moving_object_get(long object_index)
{
	return (s_moving_object *)((s_moving_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

/* actor_lifecycle.cpp: the radius within which the actor counts as arrived */
real actor_get_arrival_radius(long actor_index);

/* actor_path_following.cpp */
void actor_path_update_direction(long actor_index);
bool actor_path_advance(long actor_index);
void actor_update_path_following(long actor_index);
bool actor_has_reached_destination(long actor_index, real radius);
bool actor_path_finish_on_arrival(long actor_index);
bool actor_start_directional_move(long actor_index, point3f const *point, vector3f const *normal, real distance, short ticks);
bool actor_get_movement_override(long actor_index, vector3f *normal);
bool actor_extend_movement_pause(long actor_index, short value);

/* actor_path_planning.cpp */
bool actor_is_following_path(long index);
void actor_reset_movement_goal(long index);
void actor_on_path_arrival(long actor_index, bool unknown);

#endif
