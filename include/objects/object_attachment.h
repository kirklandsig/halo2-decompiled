/* Covers object attachment, scenario creation, physics, visibility and deletion.
   An attached object moves with a node on its parent. Objects also carry lights, sounds and effects.
   Placement, motion and changes of structure determine which clusters contain them.
   Clusters are regions of the map joined by portals. A structure is a section of the level that loads as a whole.
   A marker is a named place on a model. A distributed client is a machine in a network game that leaves
   decisions to the host. This file also declares the client's melee hit report. */

#ifndef OBJECT_ATTACHMENT_H
#define OBJECT_ATTACHMENT_H

#include "base_definitions.h"
#include "layout_checks.h"

/* s_object_attachment_slot.kind */
enum e_object_attachment
{
	_attachment_light = 0,
	_attachment_looping_sound = 1,
	_attachment_effect = 2,
	_attachment_contrail = 3,
	_attachment_beam_flare_or_liquid = 5
};

/* One attachment in the object definition. Its position in the list selects a slot on the live object.
   The two function names refer to object functions, named values that drive tints, sounds and effects.
   s_contrail_attachment in contrail_points.h reads tint_index as a signed short. */
struct s_attachment_definition
{
	dword group;  /* tag group selects the attachment kind */
	long tag_index;  /* NONE leaves the slot empty */
	long marker_name;  /* string ID on the model */
	word tint_index;  /* object tint for a light, effect or contrail */
	byte unknown0e[2];
	long function_name;  /* light color blend, sound or contrail scale, or first effect scale */
	long second_function_name;  /* second effect scale */
};
CHECK_SIZE(s_attachment_definition, 0x18);
CHECK_OFFSET(s_attachment_definition, marker_name, 8);
CHECK_OFFSET(s_attachment_definition, tint_index, 0xc);
CHECK_OFFSET(s_attachment_definition, function_name, 0x10);
CHECK_OFFSET(s_attachment_definition, second_function_name, 0x14);

/* A slot in the object's attachment block. A missing or unrecognized tag leaves signed_kind
   and index at NONE. The unsigned kind reads as 0xff in that case. */
struct s_object_attachment_slot
{
	union
	{
		byte kind;
		char signed_kind;
	};
	byte unknown01[3];
	long index;  /* live instance in the pool for this kind, or NONE */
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

/* Requests rest or wakes the object. Units, machines, crates and creatures with active physics and
   a physics component leave rest to their rigid bodies. A wake request clears the physics rest flag.
   Waking a sleeping object wakes its ancestors too. For items and projectiles it owns, the host
   marks the rest state for comparison even on repeated requests. It reports only changes. */
void __stdcall object_set_physics_at_rest(long object_index, bool at_rest);

/* Requests a blend from the current node orientations over the given seconds.
   Requires stored orientations and a model. A blend with more time left continues.
   Even without a new blend, the object wakes, along with its parents if it was asleep. */
void __fastcall object_blend_node_orientations(long object_index, real seconds);

/* Sets the scale and refreshes nodes and bounds. Ignores NONE and nonpositive scales.
   With stored orientations, requests a blend over the given seconds and rescales the previous
   root node's scale and translation by old scale / new scale even if no blend starts. */
void __fastcall object_change_scale(long object_index, real scale, real seconds);

/* Tells whether the topmost parent of an object is entered in the clusters of the map. */
bool __fastcall object_root_is_in_clusters(long object_index);

/* Changes visibility and refreshes the collision record for collidable objects in clusters.
   If the root is in clusters, tries to remove or reconnect lights.
   Repeating the current setting has no effect. */
void __fastcall object_hide_or_show(long object_index, bool hide);

/* Makes an object without a parent active, so that it is updated, if it is in a cluster of the map. */
void __fastcall object_make_active(long object_index);

/* Clears the active and post-physics update flags on an active object. */
void __fastcall object_make_inactive(long object_index);

/* Writes world directions, rotating through the parent node for a child. Either output may be NULL. */
void __fastcall object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);

/* Detaches an object from its parent, if it has one. A seated unit asks to leave its seat at once instead.
   Other bipeds and vehicles are also pushed away from the parent. */
void __stdcall object_detach_by_type(long object_index);

/* Marks the object and its children for deletion and notifies other systems.
   A distributed client leaves replicated children for the host to delete, detaching them
   or requesting an immediate seat exit. */
void __stdcall object_prepare_for_freeing(long object_index, bool unused);

/* Releases widgets, attachments, physics and storage throughout the subtree. With detach set, first
   unlinks the starting object from its parent, deactivates it and removes its cluster links. */
void __stdcall object_free_with_children(long object_index, bool detach);

/* Detaches the child, tries to preserve its world pose and copies the parent's linear and angular velocities.
   A movement callback can turn a detached biped upright.
   Clears the variant child flag and rejoins clusters if the root was registered. Requires a parent.
   Rejected placement requests deletion except for replicated children on distributed clients. */
void __fastcall object_detach_from_parent(long object_index);

/* Returns true if a player could see the object for cleanup purposes. Checks the root's
   visible clusters, zoom, object radius, aim and model range without tracing a line of sight. */
bool __fastcall object_is_seen_by_player(long object_index);

/* Refreshes the object's bounds and returns true if it updates the sphere used for cluster membership.
   For a linked object, a move of more than 0.1 world units or a change of radius renews the links.
   Unlinked objects always return true without joining clusters. */
bool __stdcall object_update_bounding_sphere(long object_index);

/* Stops and wakes an object after a teleport and tries to rebuild its physics at the new place. */
void __fastcall object_reset_for_teleport(long object_index);

/* Takes an object and its lights out of the clusters of the map. */
void __stdcall object_remove_from_clusters(long object_index);

/* Tries to move the object out of a wall. The trace from point ignores the object and ignore_unit_index.
   A clear path to an object already in a cluster succeeds without moving it. Otherwise the function
   returns false if the trace ends outside all clusters. An endpoint in a cluster gives true even
   if placement fails and requests deletion. Replicated objects on
   distributed clients escape this deletion request. */
bool __stdcall object_move_out_of_wall(long object_index, point3f const *point, long ignore_unit_index);

/* Requests melee damage from the host for a local unit on a distributed client.
   The client must have received the unit's simulation entity. The hit must name a replicated
   object or, without an object, a surface in the level's binary space partition (BSP). */
void __stdcall simulation_event_request_melee_damage(
	long unit_index, s_unit_melee_hit const *hit, long damage_definition_index);

/* Makes all objects inactive and takes them out of the clusters before the structure is unloaded. */
void objects_leave_structure_bsp();

/* Registers the object in up to 256 clusters and updates its activity, which can request deletion.
   Its sphere selects the clusters unless a flag selects the whole map. Pass the address of an
   s_location or zero to try the sphere center and then the object's position.
   Registration flags are set even without links. */
void __stdcall object_add_to_clusters(long object_index, long supplied_location);

/* Starts the object's lights, looping sounds, effects and contrails. Failed creation leaves
   the kind set and the index at NONE. Beams, lens flares and liquids get only a slot. */
void __stdcall object_start_attachments(long object_index);

/* Adds parentless objects to the new structure's clusters unless they are kept out of the world. Restores baked
   lighting and reconnects unattached lights after notifying the objects. */
void objects_enter_structure_bsp();

/* Tries to align the object's marker with the target. The object turns even if the move fails. */
void __fastcall object_move_by_marker(
	long object_index, s_object_marker const *marker, transform4x3f const *target);

/* Creates an object from a scenario placement, whose palette entry names the tag. With check_local_creation
   set, a distributed client leaves replicated objects to the host. start_at_rest requests rest for units,
   machines, crates and creatures.
   Returns the object index after placement and simulation setup, or NONE for a name in use,
   rejected placement or failed creation. */
long __fastcall object_create_from_scenario(
	s_scenario_object_placement const *datum, long type, long placement_index, s_scenario_block *palette,
	bool check_local_creation, bool start_at_rest);

/* Updates pose, velocities and rest state from physics. Without active physics the object
   inherits its parent's rest state or rests if it has no parent.
   The first tick with no active body keeps the last pose and velocities as the object rests.
   Otherwise a movable main body supplies the pose unless animation tracks a point.
   When copying the pose with any body active, the first body supplies velocities. A rotation
   lock preserves orientation and angular velocity. Other updates with bodies zero both velocities. */
void __stdcall object_copy_physics_motion(long object_index);

/* Attaches the child to a node of the parent. The child's pose is stored relative to that node, so its world
   pose stays the same. Does nothing if the child has a parent or sibling link, is an item carried by someone
   else or would become its own ancestor. */
void __stdcall object_link_to_parent_node(long parent_index, long child_index, short node);

/* Attaches the child at the parent's marker. A child_marker_name of zero or NONE places the child's
   origin there. A missing named marker falls back to the object's first node. The function deactivates
   the child, removes its cluster links and tries to move it before checking the parent link.
   Rejection of the link does not undo these steps. */
void __stdcall object_attach_by_markers(
	long parent_index, long parent_marker_name, long child_index, long child_marker_name);

/* Creates the child objects listed by the object's model variant and tries to attach them at their
   markers. The children get the parent's damage owner. Without a variant the function does nothing.
   It skips missing tags. Even unattached children get the variant child flag. */
void __stdcall object_create_variant_objects(long object_index);

#endif
