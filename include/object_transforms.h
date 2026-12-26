/* Object placement and animation determine where an object and its nodes are in the world. */

#ifndef OBJECT_TRANSFORMS_H
#define OBJECT_TRANSFORMS_H

#include "base_definitions.h"

struct transform4x3f;
union vector3f;
struct s_object_link_iterator;
struct s_object_cluster_record;
struct s_object_cluster_reference;
struct s_object_cluster_iterator;
struct s_effect_owner;
struct s_placement_identifier;
union point3f;
struct s_render_model_default_nodes;
struct s_animation_state;
struct s_location;

/* Builds an object's matrix in the world from its position and axes and the parent node it is on. The
   object's scale and mirroring are not in it; object_build_root_matrix handles those. */
transform4x3f *__fastcall object_compute_world_transform(long object_index, transform4x3f *matrix);

/* Stores an object's linear and angular velocity, either of which may be NULL to stay as it is, and marks
   them for sending over the network unless skip_update is set. */
void __fastcall object_store_velocities(
	long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity,
	bool skip_update);

/* Checks whether the object globals exist and objects are at present connected to the map. */
long __fastcall objects_are_connected_to_map();

/* Takes an object's Havok component out of the physics world and clears its physics flag. */
void __fastcall object_physics_remove_from_world(long object_index);

/* Puts an object's Havok component into the physics world and sets its physics flag. */
void __stdcall object_physics_add_to_world(long object_index);

/* Returns the marker name of one attachment in an object's definition, or -1. */
long __fastcall object_definition_attachment_marker(long object_index, short entry_index);

/* Returns the next cluster of a walk over the clusters an object is in, or -1. Like the other walks here,
   it loads the following entry into the cache ahead of time. */
short __fastcall object_cluster_walk_advance(s_object_link_iterator *iterator);

/* Fills the type, collision flags and bounding sphere kept for an object in each cluster it is in. */
void __fastcall object_build_cluster_record(long object_index, s_object_cluster_record *record);

/* Rebuilds the record of a collidable object in the clusters it is in. */
void __fastcall object_refresh_cluster_record(long object_index);

/* Starts a walk over the collidable objects in a cluster and returns the first, or -1. */
long __fastcall cluster_first_collidable_object(
	long cluster_index, s_object_cluster_reference **record, s_object_cluster_iterator *iterator);

/* Returns the next collidable object of a cluster walk and its record, or -1. */
long __fastcall cluster_next_collidable_object(
	s_object_cluster_reference **record, s_object_cluster_iterator *iterator);

/* Fills the data for creating an object with defaults. object_index is the object that creates it, or
   NONE: a biped or vehicle passes on its team and player. Without an owner the owner fields are NONE. */
void __fastcall object_placement_set_defaults(
	void *data, long tag_index, long object_index, s_effect_owner const *owner);

/* Finds the scenario's placement entry that an identifier names, and its index, or NULL. Only identifiers
   of source 0 and 1 name a placement. */
void *__stdcall scenario_find_placed_object(s_placement_identifier const *identifier, long *index_out);

/* Which objects objects_search_by_radius looks at, or 0 for all */
enum
{
	k_search_collidable_objects_flag = 1,
	k_search_noncollidable_objects_flag = 2,
};

/* Returns the number of distinct objects stored whose bounds touch or overlap the search sphere. */
short __stdcall objects_search_by_radius(
	long mask, dword type_mask, void const *location, point3f const *position, real radius, long *objects,
	short maximum_count);

/* Adds to the orientations the animations of the graph that a named value of the object drives. */
void __stdcall object_apply_function_animations(
	long object_index, s_render_model_default_nodes *render_model, s_animation_state *state, long node_mask,
	long node_count, byte *orientations);

/* Turns an object's node matrices back into orientations relative to each node's parent, so that an
   animation can go on from where physics left the nodes. node_mask is a bit vector of the nodes to do;
   0 means all. */
void __fastcall object_orientations_from_matrices(long object_index, long node_mask);

/* Applies an impulse through the root of the attachment chain. */
void __stdcall object_apply_impulse(
	long object_index, long node_index, point3f const *point, vector3f const *impulse,
	vector3f const *linear_velocity_change);

/* A NULL point keeps the position. */
void __fastcall object_set_position_and_axes(
	long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool forces_physics_update);

/* Returns the node matrices for drawing. */
transform4x3f const *__stdcall object_nodes_complete_for_rendering(
	long object_index, byte const *region_sections, transform4x3f const *input_matrices);

void __fastcall vector3f_negate(vector3f const *vector, vector3f *result);

#endif
