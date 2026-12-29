/* Places objects in the world, updates their physics and animated nodes, and searches for them by cluster, a
   region of the level that keeps lists of the objects in it. Also gives the defaults for a new object, the scenario
   placement of an object and the marker of an attachment.
   object_set_position_and_axes moves an object. objects_search_by_radius finds the objects near a point. */

#ifndef OBJECT_TRANSFORMS_H
#define OBJECT_TRANSFORMS_H

#include "base_definitions.h"

/* The partitions that objects_search_by_radius searches: objects that can collide and objects that cannot.
   Zero searches both. */
enum
{
	k_object_search_all_partitions = 0,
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
   object_build_root_matrix in object_transforms.cpp handles the object's own scale and mirroring. */
transform4x3f *__fastcall object_compute_world_transform(long object_index, transform4x3f *matrix);

/* Stores linear velocity in world units per second and angular velocity in radians per second.
   Only the object's record changes. Its physics bodies keep their motion.
   NULL leaves that velocity unchanged. Unless skip_update is set, the host marks the supplied velocities for a
   network update if it owns the object's replication entity, the record that keeps the other machines up to
   date. */
void __fastcall object_store_velocities(
	long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity,
	bool skip_update);

/* Returns 1 while a section of the level (a structure BSP) is loaded for objects to enter, otherwise 0.
   It does not tell whether every object is in the map. The flag is set just before the objects are connected,
   and attached objects and objects marked as removed from the world are left out. */
long __fastcall objects_are_connected_to_map();

/* Takes an object out of the physics world: removes its physics component, which holds its rigid bodies and joints, if
   it has one. The object keeps the component. Always clears the object's physics_active flag. */
void __fastcall object_physics_remove_from_world(long object_index);

/* Puts an object into the physics world: adds its physics component if it has one. Always sets the object's
   physics_active flag. */
void __stdcall object_physics_add_to_world(long object_index);

/* Returns the name of the marker, a named place on the model, that an attachment sits at. The object's definition
   lists its attachments, such as lights, sounds and effects. Returns NONE for an index outside that list. */
long __fastcall object_definition_attachment_marker(long object_index, short attachment_index);

/* Returns the next cluster index for the object's topmost parent, or NONE at the end.
   Start the walk with object_cluster_walk_begin. */
short __fastcall object_cluster_walk_advance(s_object_link_iterator *iterator);

/* Fills the type, collision flags and bounding sphere kept for an object in each cluster it is in. */
void __fastcall object_build_cluster_record(long object_index, s_object_cluster_record *record);

/* Brings the record that each cluster keeps for an object (type, collision flags and bounds) up to date.
   Does nothing unless the object can collide and is in clusters already. */
void __fastcall object_refresh_cluster_record(long object_index);

/* Starts a walk over the collidable objects in a cluster. Returns the first object's index and points *record at
   the cluster's record of it. An empty cluster gives NONE and leaves *record alone. */
long __fastcall cluster_first_collidable_object(
	long cluster_index, s_object_cluster_reference **record, s_object_cluster_iterator *iterator);

/* Continues that walk: returns the next object's index and sets *record. Returns NONE at the end without changing
   *record. */
long __fastcall cluster_next_collidable_object(
	s_object_cluster_reference **record, s_object_cluster_iterator *iterator);

/* Fills placement_data, an s_object_placement_data, with the defaults for a new object of the tag tag_index.
   creator_index is the object that creates it, or NONE. A biped or vehicle passes on its team and player.
   owner gets the credit for damage that the new object does. A null owner leaves that credit empty. */
void __fastcall object_placement_set_defaults(
	void *placement_data, long tag_index, long creator_index, s_effect_owner const *owner);

/* Returns a pointer to the scenario placement with the given unique ID, type and source.
   _placement_source_with_origin_bsp also requires the same origin BSP, the section of the map where the object
   originates. _placement_source_ignoring_origin_bsp accepts any. Returns NULL for any other source or no match.
   index_out may be NULL. On success it receives the placement's index among those of its type.
   On failure it stays unchanged. */
void *__stdcall scenario_find_placed_object(s_placement_identifier const *identifier, long *index_out);

/* Lists up to maximum_count distinct objects whose bounds touch the sphere. Returns the count written.
   location must point to an s_location. The search spreads from its cluster, and a cluster_index of NONE finds
   nothing. partition_mask takes the flags above and type_mask has one bit per object type. Zero selects all for
   either mask. */
short __stdcall objects_search_by_radius(
	long partition_mask, dword type_mask, void const *location, point3f const *position, real radius, long *objects,
	short maximum_count);

/* Blends in the animations that follow a named value of the object. The value selects a frame (0 for first,
   1 for last) or weights an animation that repeats with game time. orientations is an array of
   real_quaternion_transform. Each holds a node's rotation, position and scale relative to the parent node, or for the
   root to the object or the world. node_mask points to selection bits or is zero for all nodes. */
void __stdcall object_apply_function_animations(
	long object_index, s_render_model_default_nodes *render_model, s_animation_state *state, long node_mask,
	long node_count, byte *orientations);

/* Recovers orientations from node matrices so animation can continue after physics.
   Nodes use their parent's coordinates or, without a parent, the object's root matrix.
   node_mask points to the selection bits or is zero for all nodes.
   Does nothing for an object without stored orientations, a model or a render model. */
void __fastcall object_orientations_from_matrices(long object_index, long node_mask);

/* Pushes and spins an object: applies a velocity change and a spin to the movable bodies of its root, the outermost
   parent or the object itself. Either vector may be NULL. Nothing happens unless the object and its root both have
   a physics component.
   With a world point and free rotation, an impulse of mass times velocity_change acts at that point and can also turn
   the body. Without a point or with locked rotation, velocity_change is added to the body's linear velocity.
   Spin times mass adds torque unless rotation is locked.
   If the object is the root, node_index can select one body by its node. Otherwise all movable bodies are pushed.
   If an attached object's acceleration scale exceeds 0.001, both vectors scale by the root's acceleration scale
   divided by the object's.
   If no body is active, the game first wakes bodies in the world except those on the fixed island.
   It does this even if none of the selected bodies can be pushed. Waking a body can also wake the root.
   The root stores both velocities only if its main body, the one that gives it its place, is selected
   and is neither fixed nor keyframed. */
void __stdcall object_apply_impulse(
	long object_index, long node_index, point3f const *point, vector3f const *velocity_change,
	vector3f const *spin);

/* Moves and turns an object. A null point keeps the position. A null forward keeps both axes.
   Supply up with forward. location is where the new position lies in the map, or NULL to have it looked up.
   The physics bodies follow, but those of a machine only with forces_physics_update. Bodies that an animation
   moves (point tracking) never follow. Bodies with locked rotation do not follow a turn without a position.
   An unattached object rejects an out-of-bounds position but still turns and updates physics and nodes.
   It rejoins clusters if it was already in them. Rejection requests deletion except for
   replicated objects on a distributed client. Even on failure, a sleeping object wakes
   along with its parents. An awake object leaves its parents alone. */
void __fastcall object_set_position_and_axes(
	long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool forces_physics_update);

/* Returns an object's node matrices, ready for drawing. Nodes that the last pose left out are added if the meshes
   to be drawn need them, and then a unit's speech and the movement of its eyes.
   Each region_sections byte selects the mesh section that a region of the model draws at this detail level, or 0xff
   for none. If one of them needs a node left out of the last pose, the object samples all the nodes left out into its
   stored orientations, unless it keeps its pose or is a ragdoll biped. It rebuilds their matrices in input_matrices
   or, with unit overlays, in the shared copy.
   A unit's overlays, such as lip motion, go into a shared copy that the next unit with overlays overwrites. Its eyes
   move in the matrices that are returned, that copy or input_matrices.
   An object still settling after its creation, or without stored orientations or a model, gets input_matrices back
   unchanged. */
transform4x3f const *__stdcall object_nodes_complete_for_rendering(
	long object_index, byte const *region_sections, transform4x3f const *input_matrices);

/* Writes the opposite of vector to result, which may be the same vector. Defined in scripted_lighting.cpp. */
void __fastcall vector3f_negate(vector3f const *vector, vector3f *result);

#endif
