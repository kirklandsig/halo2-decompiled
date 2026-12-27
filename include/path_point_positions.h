/* Actors and scripts can give a path point in world space or relative to a moving object.
   These records locate the points in a scenario and let actors measure the distance and direction between them. */

#ifndef PATH_POINT_POSITIONS_H
#define PATH_POINT_POSITIONS_H

#include "real_math_types.h"

/* When binding_index is NONE, the point is in world space. Otherwise binding_index selects the
   entry in g_path_node_bindings for the object node the point is relative to (indices 0 to 99).
   Conversion to world space keeps the stored coordinates if the object or node is missing. */
struct s_path_node_position
{
	point3f point;
	short binding_index;
};

enum
{
	k_high_word_shift = 16,
	k_point_reference_mask = 0xffff,
	k_actor_path_step_count = 4
};

/* One step of the route the actor keeps from a path search. */
struct s_actor_point_entry
{
	short type; /* NONE for ordinary walking and flight. Otherwise the type of jump, climb or vertical move. */
	short unused_step_value; /* Smoothing copies this zero from the first step it scans. */
	long sector_index; /* Sector of the walkable ground, or NONE for a flight step. */
	short surface_index; /* The link to this point in the pathfinding surfaces, or NONE. */
	short unknown0a;
	s_path_node_position point;
};

/* A point in a scenario point set. A script reference holds the set index in the high word
   and the point index in the low word. */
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
	byte flags; /* Bit 1 marks a set for weapon deployment in the loaded BSP. */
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
   Measure points relative to the same node as stored. Measure all others in world space. */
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
