/* The list of circular obstacles on the ground plane that a path is steered around
   (path_obstacles_and_smoothing.cpp). */

#ifndef PATH_OBSTACLES_AND_SMOOTHING_H
#define PATH_OBSTACLES_AND_SMOOTHING_H

#include "base_definitions.h"
#include "real_math_types.h"

/* Each obstacle takes 0x14 bytes. Bit 0 lets a retry ignore a biped moving ahead or the attractor.
   A retry can reassign bit 0 to destructible objects (bit 3) in one group. Bit 1 marks overlap with
   the goal. Bits 4 through 8 allow smashing, jumping over, vaulting, climbing and leaping onto the
   object, respectively. Bit 9 marks a friendly vehicle driving ahead. */
struct s_obstacle
{
	word flags;
	/* the group of overlapping obstacles it is in */
	short group;
	long object_index;
	point2f center;
	real radius;
};

/* The obstacles (0x50c bytes). flag0_count and flag3_count count bits 0 and 3 at insertion.
   Changing the flags during a retry leaves these counts unchanged. */
struct s_obstacle_list
{
	short group_count;
	short count;
	short flag0_count;
	short flag3_count;
	byte unknown08[4];
	s_obstacle obstacles[64];
};

short obstacle_list_find_containing(s_obstacle_list const *list, short ignore_index, point2f const *point, real radius);

struct s_path_settings;
struct s_obstacle_hit;
struct s_path_search_state;
struct s_path_step_view;

/* The directions from the point that pass the obstacle, grown by the radius and 1/256, on either side. At
   the obstacle's center they are fixed: along -y and y, with a tangent length of 0. */
void __fastcall obstacle_tangent_directions(
	point2f const *point, s_obstacle_list const *list, short index, real radius, point2f *left,
	point2f *right, real *tangent_length);

/* Adds an ungrouped obstacle and counts flags at insertion. Returns false if the list is full. */
bool __fastcall obstacle_list_add(
	s_obstacle_list *list, word flags, point2f const *center, long object_index, real radius);

/* Collects nearby physics spheres that pass the object, team and path filters. */
void __stdcall obstacle_list_collect_nearby(
	long actor_index, byte flags, s_path_settings const *settings, s_obstacle_list *obstacles,
	s_obstacle_list *blocking_obstacles, point3f const *position, real radius, vector3f const *direction,
	vector3f const *previous_direction, long unit_index, long ignore_index);

/* Finds the nearest hit strictly before maximum_distance after expanding each circle by radius. */
bool __fastcall obstacle_list_cast_ray(
	s_obstacle_list const *list, short ignore_index, point2f const *origin, point2f const *direction,
	real radius, real maximum_distance, bool ignore_flagged, s_obstacle_hit *hit);

/* Numbers the groups of obstacles that overlap when each is grown by the radius. */
void __fastcall obstacle_list_group(s_obstacle_list *list, real radius);

/* Skips intermediate walking steps where a straight path is clear and preserves special links. Accepts a
   corner waypoint if both legs trace clear. Stops at four steps or after emitting a step more than 20
   units from the start. */
void __stdcall path_smooth_steps(
	s_path_search_state *query, short count, s_path_step_view const *points, short *result_count,
	s_path_step_view *result, bool *complete);

#endif
