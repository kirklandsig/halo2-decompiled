/* Path points: places in world space or relative to a moving part of an object, such as a lift
   (s_path_node_position). The header has the steps of an actor's route, which hold such points, the points that a
   level offers its scripts, and the functions that give the distance and direction between two points. */

#ifndef PATH_POINT_POSITIONS_H
#define PATH_POINT_POSITIONS_H

#include "real_math_types.h"

/* A path point. When binding_index is NONE, the point is in world space. Otherwise binding_index selects the
   entry in g_path_node_bindings for the object node the point is relative to (indices 0 to 99).
   Conversion to world space keeps the stored coordinates if the object or node is missing. */
struct s_path_node_position
{
	point3f point;
	short binding_index;
};

enum
{
	/* A script's reference to a point holds the index of the point set in its high word and that of the point in
	   its low word. */
	k_high_word_shift = 16,
	k_point_reference_mask = 0xffff,
	k_actor_path_step_count = 4 /* the most steps of a route that an actor keeps */
};

/* One step of the route the actor keeps from a path search. */
struct s_actor_point_entry
{
	short type; /* NONE for ordinary walking and flight. Otherwise the kind of move, an e_pathfinding_link_type
	               (pathfinding_surfaces.h). */
	short unused_step_value; /* Smoothing copies this zero from the first step it scans. */
	long sector_index; /* Sector of the walkable ground, or NONE for a flight step. */
	short link_index; /* The link that leads to this point, an index in s_pathfinding_data::links, or NONE. */
	short unknown0a;
	s_path_node_position point;
};

/* A point that a level offers its scripts, in a point set of the scenario. */
struct s_scenario_script_point
{
	byte unknown00[0x20];
	s_path_node_position position;
	long sector_index;
	real facing; /* Heading in radians from the positive x axis. */
	byte unknown38[4];
};

/* The scenario groups points by structure BSP, the part of the level they belong to.
   Actors look for weapon positions in sets marked for deployment. */
struct s_scenario_point_set
{
	byte unknown00[0x20];
	long point_count;
	s_scenario_script_point *points;
	short bsp_index;
	byte unknown2a[2];
	byte flags; /* k_deployment_point_set_flag in actor_behavior_deploy_weapon.cpp marks a set for weapon deployment.
	               Actors use such a set only if bsp_index is the loaded BSP. */
	byte unknown2d[3];
};

/* Scripts look up point sets in the first scripting block of the scenario. */
struct s_scenario_scripting_data
{
	long point_set_count;
	s_scenario_point_set *point_sets;
};

/* The part of the loaded scenario that leads to script points. */
struct s_scenario_scripting_view
{
	byte unknown000[0x1d8];
	long scripting_data_count;
	s_scenario_scripting_data *scripting_data;
};

/* Return the distance between two path points and its square, respectively.
   Two points with the same binding_index are compared by their stored coordinates.
   With different bindings, each point uses world coordinates if conversion succeeds.
   A point whose conversion fails keeps its stored coordinates. */
real path_point_distance(s_path_node_position const *first, s_path_node_position const *second);
real path_point_distance_squared(s_path_node_position const *first, s_path_node_position const *second);

/* Returns the squared distance in world space between a path point and a point that is already in world space. */
inline real path_point_world_distance_squared(s_path_node_position const *first, point3f const *second);

/* Write the displacement in world space from the first argument to the second.
   path_point_vector_between starts at a path point. path_point_vector_from_world starts
   at a position already in world space. */
void path_point_vector_between(s_path_node_position const *first, s_path_node_position const *second, vector3f *out);
void path_point_vector_from_world(point3f const *start, s_path_node_position const *end, vector3f *out);

#endif
