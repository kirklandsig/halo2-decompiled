/* An attached object's position and orientation are relative to a node on its parent. */

#ifndef OBJECT_ATTACHMENT_H
#define OBJECT_ATTACHMENT_H

#include "base_definitions.h"
#include "layout_checks.h"

// Function names drive light and sound levels and the two scales of an effect.
struct s_attachment_definition
{
	dword group;
	long tag_index;
	long marker_name;
	word tint_index;
	byte unknown0e[2];
	long function_name;
	long second_function_name;
};
CHECK_SIZE(s_attachment_definition, 0x18);
CHECK_OFFSET(s_attachment_definition, marker_name, 8);
CHECK_OFFSET(s_attachment_definition, tint_index, 0xc);
CHECK_OFFSET(s_attachment_definition, function_name, 0x10);
CHECK_OFFSET(s_attachment_definition, second_function_name, 0x14);

/* s_object_attachment_slot.kind */
enum e_object_attachment
{
	_attachment_light = 0,
	_attachment_looping_sound = 1,
	_attachment_effect = 2,
	_attachment_contrail = 3,
	_attachment_beam_flare_or_liquid = 5
};

// Each slot pairs a live attachment with its kind so it can be released with the object.
struct s_object_attachment_slot
{
	union { byte kind; char signed_kind; };  /* release tests for NONE */
	byte unknown01[3];
	long index;
};
CHECK_SIZE(s_object_attachment_slot, 8);
CHECK_OFFSET(s_object_attachment_slot, index, 4);

union vector3f;
union point3f;
struct s_unit_melee_hit;
struct s_object_marker;
struct transform4x3f;
struct s_scenario_object_placement;
struct s_scenario_block;

/* Sets the rest flag or wakes the object and its parents. */
void __stdcall object_set_physics_at_rest(long object_index, bool at_rest);

/* Starts a timed blend of an object's node orientations over the given seconds and wakes the object. A
   longer blend that still runs is left alone. */
void __fastcall object_blend_node_orientations(long object_index, real seconds);

/* Changes the scale of an object, blending from the old size over the given seconds. */
void __fastcall object_change_scale(long object_index, real scale, real seconds);

/* Tells whether the topmost parent of an object is entered in the clusters of the map. */
bool __fastcall object_root_is_in_clusters(long object_index);

/* Hides or shows an object, and takes its lights out of the map or puts them back. */
void __fastcall object_hide_or_show(long object_index, bool hide);

/* Makes an object without a parent active, so that it is updated, if it is in a cluster of the map. */
void __fastcall object_make_active(long object_index);

/* Makes an active object inactive, so that it is no longer updated. */
void __fastcall object_make_inactive(long object_index);

/* Gets the forward and up vectors of an object in the world, through the node of its parent. */
void __fastcall object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);

/* Detaches an object from its parent, if it has one. Bipeds and vehicles are pushed off it. */
void __stdcall object_detach_by_type(long object_index);

/* Marks an object and its children for deletion and tells the other systems about it. On a client,
   children that the host replicates are detached instead and stay. */
void __stdcall object_prepare_for_freeing(long object_index, bool unused);

/* Frees an object and its children, with their widgets, attachments and physics. */
void __stdcall object_free_with_children(long object_index, bool detach);

/* Restore the child's world pose from its parent node. The child inherits both
   velocities directly from the parent. */
void __fastcall object_detach_from_parent(long object_index);

/* Tests visibility for cleanup in the root's visible clusters. */
bool __fastcall object_is_seen_by_player(long object_index);

/* Updates the bounds, using rigid bodies for active crates when available. */
bool __stdcall object_update_bounding_sphere(long object_index);

/* Stops an object that was moved at once and builds its physics again at the new place. */
void __fastcall object_reset_after_teleport(long object_index);

/* Takes an object and its lights out of the clusters of the map. */
void __stdcall object_remove_from_clusters(long object_index);

/* A clear path to an object already in a cluster succeeds without moving it. Otherwise the object moves to
   the trace position if that position has a cluster, or the function returns false. */
bool __stdcall object_move_out_of_wall(long object_index, point3f const *point, long ignore_unit_index);

/* Reports to the host, from a client, what the melee attack of a local player hit. */
void __stdcall simulation_event_request_melee_damage(long unit_index, s_unit_melee_hit const *hit, long damage_definition_index);

/* Makes all objects inactive and takes them out of the clusters before the structure is unloaded. */
void objects_leave_structure_bsp();

/* Links the object to clusters reached by its sphere or to the entire map and updates activity. */
void __stdcall object_add_to_clusters(long object_index, long supplied_location);

/* Creates the lights, looping sounds, effects and contrails that the definition attaches to an object. */
void __stdcall object_start_attachments(long object_index);

/* Adds parentless objects to the new structure's clusters unless their placement is hidden. Restores baked
   lighting and reconnects unattached lights after notifying the objects. */
void objects_enter_structure_bsp();

/* Moves and turns the object so its marker matches the target position and orientation. */
void __fastcall object_move_by_marker(
	long object_index, s_object_marker const *marker, transform4x3f const *target);

/* Creates the object of a scenario placement, unless its name is in use, and replicates it. */
long __fastcall object_create_from_scenario(
	s_scenario_object_placement const *datum, long type, long placement_index, s_scenario_block *palette,
	bool test_placement, bool enabled);

/* Copies position, orientation and velocity from the rigid body of an object, and notes whether it rests.
   An object without active physics rests when its parent does, or always if it has none. */
void __stdcall object_copy_physics_motion(long index);

/* Keep the world pose when joining a parent. Reject an existing parent or sibling link,
   an item carried by someone else, or a cycle in the parent chain. */
void __stdcall object_link_to_parent_node(long parent_index, long child_index, short node);

/* Attaches an object to a parent so that its marker meets the marker of the parent. Without a name for the
   object's own marker, its origin goes there. */
void __stdcall object_attach_by_markers(
	long parent_index, long parent_marker_name, long child_index, long child_marker_name);

/* Creates the children listed by the model variant and attaches them at their markers. Detaching clears
   the flag that identifies a variant child. */
void __stdcall object_create_variant_objects(long index);

#endif
