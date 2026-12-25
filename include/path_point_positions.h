/* Path points: positions that can be relative to a node of a machine or another object, so that they move
   with it. Also the changes to and from the world and the distances between them. */

#ifndef PATH_POINT_POSITIONS_H
#define PATH_POINT_POSITIONS_H

#include "real_math_types.h"

/* When output_index is NONE, the point is in world space. Otherwise output_index selects the
   entry in g_path_node_bindings for the object node the point is relative to. */
struct s_path_node_position
{
	point3f point;
	short output_index;
};

/* A script point reference packs the point set in the high word and the point in the low word. */
struct s_scenario_script_point
{
	byte unknown00[0x20];
	s_path_node_position position;
	long sector_index;
	real facing;
	byte unknown38[4];
};

struct s_scenario_point_set
{
	byte unknown00[0x20];
	long point_count;
	s_scenario_script_point *points;
	short bsp_index;
	byte unknown2a[2];
	byte flags;
	byte unknown2d[3];
};

struct s_scenario_scripting_data
{
	long point_set_count;
	s_scenario_point_set *point_sets;
};

struct s_scenario_scripting_view
{
	byte unknown000[0x1d8];
	long scripting_data_count;
	s_scenario_scripting_data *scripting_data;
};

real path_point_distance_squared(s_path_node_position const *first, s_path_node_position const *second);
inline real path_point_world_distance_squared(s_path_node_position const *first, point3f const *second);

real path_point_distance(s_path_node_position const *first, s_path_node_position const *second);
/* Both vectors are in world space and run from the first argument to the second. */
void path_point_vector_between(s_path_node_position const *first, s_path_node_position const *second, vector3f *out);
void path_point_vector_from_world(point3f const *start, s_path_node_position const *end, vector3f *out);

#endif
