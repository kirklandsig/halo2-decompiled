// stubs for Havok functions not decompiled yet
// whose addresses matched code takes

#include "agent_table_2e5d50.h"
#include "tagged_objects_2e4ff0.h"
#include "sweep_batches_2e50d0.h"
#include "motion_description_3115a0.h"
#include "pair_agents_2eab70.h"
#include "derived_311920.h"
#include "stream_holder_2d8e70.h"
#include "convex_search_3048a0.h"
#include "point_triangle_308d90.h"
#include "string_helpers_2d8c90.h"
#include "placed_shape_312800.h"
#include "joined_groups_3720a0.h"
#include "slot_table_372a40.h"



// handlers of the pair table (0x2e5d50) not decompiled yet




struct s_havok_grid_sweep_state;
struct s_havok_grid_sweep_segment;

class c_havok_grid_sweep_traversal
{
public:
	void havok_grid_walk_sweep_cells(s_havok_grid_sweep_state *walk, char const *cells, s_havok_grid_sweep_segment const *segment);
};














// callees of matched functions not decompiled yet












struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;

struct s_havok_sphere_walk;

class c_havok_tree_sphere_query
{
public:
	void havok_tree_walk_sphere_cells(s_havok_sphere_walk const *box, unsigned char const *node);
};

struct s_havok_shape_ray;
struct s_havok_ray_context;
class c_collision_instance_query;

struct s_havok_tree_cast_answer
{
	s_havok_tree_cast_answer() {}

	bool hit;
};

struct s_havok_ray_walk_state;
struct s_havok_grid_ray;

struct c_havok_tree_ray_cast
{
	s_havok_tree_cast_answer havok_tree_cast_ray(void const *shape, void const *tree, void const *ray, void *output);
	void havok_tree_collect_ray_hits(void const *shape, void const *tree, s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback);
	void havok_tree_walk_ray_cells(s_havok_ray_walk_state *pending, void const *root, s_havok_grid_ray *const ray);
};



// (c_havok_axis_sweep is declared in axis_sweep_2e1090.h, through c_havok_sweep_batches.h)




struct s_havok_step_timing;

class c_havok_world_stepper
{
public:
	void function_30fcb0(s_havok_step_timing const *description);
	void havok_world_integrate_islands(s_havok_step_timing const *description);
	void havok_world_split_disconnected_islands();
};

class c_havok_island_narrow_phase
{
public:
	void havok_broad_phase_sweep_island(void const *step, void const *input);
	void havok_narrow_phase_search_pairs(void const *input);
};

// Havok round havok18: callees of the queries passed on with their sides changed











class c_havok_box_contact_manifold;

struct s_havok_box_box_contact;

// whether a contact was found
class c_havok_box_contact_found
{
public:
	c_havok_box_contact_found() {}

	char value;
};

class c_havok_box_box_query
{
public:
	void havok_box_update_contact_manifold(c_havok_box_contact_manifold *manifold);
	void havok_box_find_deepest_contact(c_havok_box_contact_found *found, s_havok_box_box_contact *contact);
};

// whether two boxes overlap, returned through a hidden pointer
class c_havok_box_overlap_result
{
public:
	c_havok_box_overlap_result() {}

	char value;
};

class c_havok_box_box_overlap_view
{
public:
	c_havok_box_overlap_result havok_box_pair_is_overlapping();
};



struct s_havok_tree_walk_state;

class c_havok_tree_sphere_collector
{
public:
	void havok_tree_collect_touching_sphere(s_havok_tree_walk_state *pending, void const *root, __m128 const *offset);
};

class c_havok_convex_penetration_query
{
public:
	long havok_convex_query_penetration(long arg_0);
};

class c_havok_indexed_island_entity;

class c_havok_entity_remover
{
public:
	void havok_broadphase_remove_entity(c_havok_indexed_island_entity *entity);
};


class c_havok_world_pair_refresher
{
public:
	void havok_world_refresh_collision_pairs();
};





// callees of the functions this round writes

// the walk that tests a tree's nodes against planes (3124 bytes, not decompiled)
struct s_havok_tree_walk_state;
struct s_havok_tree_node_box;
class c_havok_tree_plane_query
{
public:
	void havok_tree_collect_within_planes(s_havok_tree_walk_state *pending, void const *root, s_havok_tree_node_box const *fixed_point);
};
