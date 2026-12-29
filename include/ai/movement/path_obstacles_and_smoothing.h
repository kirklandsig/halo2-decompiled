/* The obstacles that an actor steers around and the smoothing of its route. An obstacle is a circle on the
   ground around part of a nearby object, or around the repeller, a point to keep away from. Smoothing shortens
   a route where the actor can walk straight to a later step. A marker gives a position and orientation for a
   move on an object. */

#ifndef PATH_OBSTACLES_AND_SMOOTHING_H
#define PATH_OBSTACLES_AND_SMOOTHING_H

#include "base_definitions.h"
#include "real_math_types.h"

enum { k_obstacle_list_capacity = 64 };

#define k_obstacle_flag_ignore_on_retry 1
#define k_obstacle_flag_overlaps_goal 2
#define k_obstacle_flag_destructible 8
#define k_obstacle_flag_smashable 0x10
#define k_obstacle_flag_jumpable 0x20
#define k_obstacle_flag_vaultable 0x40
#define k_obstacle_flag_climbable 0x80
#define k_obstacle_flag_leapable 0x100
#define k_obstacle_flag_friendly_vehicle 0x200

#define k_obstacle_collect_ignore 1 /* Apply the path's maximum ignore priority. */
#define k_obstacle_collect_jump 2
#define k_obstacle_collect_smash 4
#define k_obstacle_collect_vault 8
#define k_obstacle_collect_leap 0x10
#define k_obstacle_collect_climb 0x20
#define k_obstacle_collect_destructible 0x40

/* One circle in the actor's obstacle list. If the detour search fails, it can try once more.
   On a retry, ray tests skip circles marked with k_obstacle_flag_ignore_on_retry.
   This flag normally marks bipeds moving ahead and the repeller. A forced retry assigns it
   only to destructible obstacles in the group that blocks the way.
   The other flags mark overlap with the goal, moves the actor can make on the object
   and friendly vehicles driving ahead. */
struct s_obstacle
{
	word flags;
	/* Group of overlapping circles, NONE until grouped. */
	short group;
	long object_index;
	point2f center;
	real radius;
};

/* A list of obstacles near a position. The avoidance search keeps two of them. The ordinary list guides the
   detour. The blocking list is for objects that the actor can act on, such as by smashing or vaulting them, and
   for friendly vehicles driving ahead. Counts of ignorable and destructible obstacles reflect the original
   flags, even after a retry. */
struct s_obstacle_list
{
	short group_count;
	short count;
	short ignorable_count;
	short destructible_count;
	byte unknown08[4];  /* Only the first short is cleared. Neither half is read. */
	s_obstacle obstacles[k_obstacle_list_capacity];
};

struct s_path_settings;
struct s_path_search_state;
struct s_actor_point_entry;

/* A ray hit identifies the nearest obstacle and its group. */
struct s_obstacle_hit
{
	real distance;
	short index;
	short group;
};

/* Returns the list index of the first circle that contains point after expansion by radius.
   The rim counts. Skips ignore_index and returns NONE if no circle qualifies. */
short obstacle_list_find_containing(
	s_obstacle_list const *list, short ignore_index, point2f const *point, real radius);

/* Writes the directions to pass on either side of the obstacle and the distance to the points of contact.
   The obstacle grows by radius plus 1/256. Within 0.0001 of its center, the right direction is -y,
   the left direction is +y and the tangent length is zero. */
void __fastcall obstacle_tangent_directions(
	point2f const *point, s_obstacle_list const *list, short index, real radius, point2f *right_direction,
	point2f *left_direction, real *tangent_length);

/* Adds an obstacle that has no group yet and returns true. Returns false if the list is full.
   Bit 0 of flags also adds one to ignorable_count, and bit 3 adds one to destructible_count. */
bool __fastcall obstacle_list_add(
	s_obstacle_list *list, word flags, point2f const *center, long object_index, real radius);

/* Appends circles on the ground plane for nearby objects in the actor's way.
   Initialize the lists before calling. Objects that the actor can act on go to blocking_obstacles
   or are skipped if it is NULL. So do friendly vehicles driving ahead when the actor is in a vehicle.
   The other objects in the way go to obstacles. unit_index and ignore_index name two objects
   to leave out. settings must not be NULL.
   direction is the proposed movement. An optional actor_forward limits maneuvers by facing.
   flags holds k_obstacle_collect_ flags. Bits 0 to 2 enable the priority limits in settings for ignoring,
   jumping over and smashing objects. An object's priority comes from its tag, or from its physics body if the
   tag gives zero. Bits 3 to 5 check for vault, leap and climb markers. Bit 6 marks destructible objects
   in the ordinary obstacle list only. */
void __stdcall obstacle_list_collect_nearby(
	long actor_index, byte flags, s_path_settings const *settings, s_obstacle_list *obstacles,
	s_obstacle_list *blocking_obstacles, point3f const *position, real radius, vector3f const *direction,
	vector3f const *actor_forward, long unit_index, long ignore_index);

/* Returns true if the ray hits an expanded circle strictly before maximum_distance and writes
   the nearest hit. Supply a unit direction. Each circle grows by radius.
   Skips ignore_index, centers that are not ahead and, if ignore_flagged, circles marked with
   k_obstacle_flag_ignore_on_retry.
   On a miss returns false with index and group NONE and distance set to maximum_distance. */
bool __fastcall obstacle_list_cast_ray(
	s_obstacle_list const *list, short ignore_index, point2f const *origin, point2f const *direction,
	real radius, real maximum_distance, bool ignore_flagged, s_obstacle_hit *hit);

/* Numbers the groups of obstacles that overlap when each is grown by the radius. */
void __fastcall obstacle_list_group(s_obstacle_list *list, real radius);

/* Skips intermediate walking steps where a straight path is clear and keeps jumps, climbs
   and vertical moves. Tries a waypoint around a blocking edge only if it finds both corners.
   Accepts the waypoint if both legs trace clear. Stops at four steps or after emitting a step
   more than 20 units from the start. Supply at least one input step. Clears complete unless
   the last step is copied directly. Without pathfinding data it returns no steps and clears complete. */
void __stdcall path_smooth_steps(
	s_path_search_state *query, short count, s_actor_point_entry const *points, short *result_count,
	s_actor_point_entry *result, bool *complete);

#endif
