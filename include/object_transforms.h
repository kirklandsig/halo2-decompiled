/* Places objects in the world, updates their physics and animated nodes, and searches for them by cluster, a
   region of the level that keeps lists of the objects in it. */

#ifndef OBJECT_TRANSFORMS_H
#define OBJECT_TRANSFORMS_H

#include "base_definitions.h"

/* Partitions searched by objects_search_by_radius. Zero searches both. */
enum
{
	k_search_collidable_objects_flag = 1,
	k_search_noncollidable_objects_flag = 2,
};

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

/* Builds an object's matrix in the world from its position and axes and the parent node it is on. Returns matrix.
   object_build_root_matrix handles the object's own scale and mirroring. */
transform4x3f *__fastcall object_compute_world_transform(long object_index, transform4x3f *matrix);

/* Stores linear velocity in world units per second and angular velocity in radians per second.
   NULL leaves that velocity unchanged. Unless skip_update is set, the host marks the supplied velocities for a
   network update if it owns the object's replication entity, the record that keeps the other machines up to
   date. */
void __fastcall object_store_velocities(
	long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity,
	bool skip_update);

/* True when the object globals exist and objects are connected to the map. */
long __fastcall objects_are_connected_to_map();

/* Takes the Havok component out of the physics world if present. The object keeps the component.
   Always clears the physics flag. */
void __fastcall object_physics_remove_from_world(long object_index);

/* Puts the Havok component into the physics world if present. Always sets the physics flag. */
void __stdcall object_physics_add_to_world(long object_index);

/* Returns the marker name for this attachment, or NONE for an index outside the tag array. */
long __fastcall object_definition_attachment_marker(long object_index, short entry_index);

/* Returns the next cluster index for the object's topmost parent, or NONE at the end.
   Start the walk with object_cluster_walk_begin. */
short __fastcall object_cluster_walk_advance(s_object_link_iterator *iterator);

/* Fills the type, collision flags and bounding sphere kept for an object in each cluster it is in. */
void __fastcall object_build_cluster_record(long object_index, s_object_cluster_record *record);

/* Updates the stored bounds and flags only for collidable objects already in clusters. */
void __fastcall object_refresh_cluster_record(long object_index);

/* Starts a cluster walk. Returns the first object and sets record, or returns NONE leaving record alone. */
long __fastcall cluster_first_collidable_object(
	long cluster_index, s_object_cluster_reference **record, s_object_cluster_iterator *iterator);

/* Returns the next object and sets record. Returns NONE at the end without changing record. */
long __fastcall cluster_next_collidable_object(
	s_object_cluster_reference **record, s_object_cluster_iterator *iterator);

/* Fills placement_data, an s_object_placement_data, with the defaults for a new object of the tag tag_index.
   object_index is the object that creates it, or NONE. A biped or vehicle passes on its team and player.
   A null owner clears the separate effect owner indices. */
void __fastcall object_placement_set_defaults(
	void *placement_data, long tag_index, long object_index, s_effect_owner const *owner);

/* Returns a pointer to the scenario placement with the given unique ID, type and source.
   Source 0 also requires the same origin BSP, the section of the map where the object originates.
   Source 1 ignores it. Returns NULL for any other source or no match. Writes the optional index
   only on success. */
void *__stdcall scenario_find_placed_object(s_placement_identifier const *identifier, long *index_out);

/* Lists up to maximum_count distinct objects whose bounds touch the sphere. Returns the count written.
   location must point to an s_location. A cluster_index of NONE finds nothing. mask selects partitions
   and type_mask has one bit per object type. Zero selects all for either mask. */
short __stdcall objects_search_by_radius(
	long mask, dword type_mask, void const *location, point3f const *position, real radius, long *objects,
	short maximum_count);

/* Blends animations into the selected node orientations. The orientations array holds one
   real_quaternion_transform per node, with rotation, position and scale relative to its parent.
   An object function supplies a named value that selects a frame (zero for first, one for last)
   or weights a repeating animation.
   node_mask holds the address of a bit vector that selects the nodes. Zero selects all nodes. */
void __stdcall object_apply_function_animations(
	long object_index, s_render_model_default_nodes *render_model, s_animation_state *state, long node_mask,
	long node_count, byte *orientations);

/* Turns an object's node matrices back into orientations relative to each node's parent, so that an
   animation can go on from where physics left the nodes. A zero node_mask selects every node. Otherwise it points
   to the bits of the nodes to update. Does nothing without stored orientations, a model or a render model. */
void __fastcall object_orientations_from_matrices(long object_index, long node_mask);

/* Applies a velocity change and a spin to the physics bodies of the object's root. The root is the outermost
   object it is attached to, or the object itself if unattached. Both the object and its root need physics
   components. Either vector may be NULL.
   For an attached object whose acceleration scale exceeds 0.001, both vectors are multiplied by the root's
   acceleration scale divided by the object's acceleration scale.
   The resulting velocity change times the body's mass is the impulse. It acts at the world point, or through
   the center if point is NULL or rotation is locked. The resulting spin times mass adds torque.
   A rotation lock also skips spin. A node on the root can select one body. Otherwise all movable root bodies
   are tried. Only a main body hit wakes the owner here and stores both velocities. */
void __stdcall object_apply_impulse(
	long object_index, long node_index, point3f const *point, vector3f const *velocity_change,
	vector3f const *spin);

/* Moves and turns an object. A null point keeps the position. A null forward keeps both axes, otherwise supply
   up too. A rejected move requests deletion except for replicated objects on a distributed client.
   Even on failure, if the object is asleep, it wakes the object and its parents.
   If the object is already awake, it leaves the parents alone. */
void __fastcall object_set_position_and_axes(
	long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool forces_physics_update);

/* Returns the node matrices for drawing an object. Each byte of region_sections selects the section (the mesh
   for one look and detail level) that a model region draws, or 0xff for none. Deferred nodes are those the
   last pose left out. When sampling is enabled and a section needs one, the object samples the whole deferred
   set into its stored orientations. Matrix updates can change input_matrices in place. A unit can add
   movement such as lip motion during speech to its pose for drawing. These overlays put the updates
   in a shared copy, which the next unit with overlays overwrites. */
transform4x3f const *__stdcall object_nodes_complete_for_rendering(
	long object_index, byte const *region_sections, transform4x3f const *input_matrices);

void __fastcall vector3f_negate(vector3f const *vector, vector3f *result);

#endif
