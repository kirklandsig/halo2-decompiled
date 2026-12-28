/* How objects enter and leave the physics world, wake their neighbors and respond to motion and impacts.
   A physics component links an object to its rigid bodies in Havok, the physics library.
   Fixed bodies stay in place. The game sets the motion of keyframed bodies.
   The velocity and impulse routines treat only the remaining bodies as movable.
   The world can evict objects when memory runs low or too many pairs of bodies overlap.
   havok_report_statistics formats the world's activity and memory counts. */

#ifndef GAME_HAVOK_WORLD_H
#define GAME_HAVOK_WORLD_H

#include "base_definitions.h"
#include "real_math_types.h"

class hkEntity;
class hkWorld;
struct s_havok_cd_body;

extern void *g_havok_memory_block;
extern hkWorld *g_physics_simulation_world;
extern long g_havok_world_entity_count;
extern short g_havok_entity_iteration_depth;

/* Sets an object's velocities. linear and angular point to vector3f values, and a null pointer leaves that
   velocity alone. Sets movable bodies only, and only the main body of a vehicle. Rotation lock blocks angular changes.
   With force set, sleeping components also take the change and wake if they are in the world. */
void __fastcall havok_object_set_velocity(long object_index, void *linear, void *angular, bool force);

/* Allocates the physics simulation's memory before the first level section begins simulation.
   Reserves the object counter and storage for components and impacts. Sets up the Havok memory
   block and scratch pool. */
void havok_allocate_simulation_resources(void);

/* Releases the physics memory with the components and impacts. The overflow pools give back their borrowed
   memory before the main allocation is released. */
void havok_release_simulation_resources(void);

/* Tells whether there is room for the physics of one more object of this definition. Only bipeds, vehicles,
   machines, crates and creatures need a free component slot. While components are disabled, the game limits
   those objects to 512. Other types always pass. */
bool __fastcall havok_object_type_can_have_component(long definition_index);

/* Sets bit 0 on the object's islands when the current set of active clusters (map regions)
   calls for activation. An attached object can stay inactive despite the request.
   An island groups bodies that wake and sleep together. The first cluster change
   on each island each tick clears its old cluster flags. */
void __fastcall havok_component_mark_islands_cluster_entered(long component_index);

/* Sets bit 1 on the object's islands when the active cluster test causes deactivation.
   An island can record both entry and exit in one tick. */
void __fastcall havok_component_mark_islands_cluster_exited(long component_index);

/* Returns true during the tick of a full component rebuild and the next three ticks.
   The game skips collision damage during these ticks. */
bool __fastcall havok_is_rebuild_recent(void);

/* Returns the key of the child shape directly below the nearest ancestor marked as the level's
   collision shape or its wrapper. Searches upward from the hit body and returns NONE if no ancestor
   has that marker. */
long __fastcall havok_cd_body_shape_key_get(s_havok_cd_body const *body);

/* Deletes the object's physics component, if it has one, and takes the object out of the count of objects with
   physics. Deleting the component already clears its owner's count flag. The flag is tested once more for
   objects counted while components were disabled, which have no component. */
void __fastcall havok_object_detach(long object_index);

/* Builds the object's physics component and adds it to the world if the object's physics is active.
   Only bipeds, vehicles, machines, crates and creatures qualify. The object's root must be in a cluster
   and the object must be clear of the deletion flag (0x10). The root is the outermost parent
   or the object itself if unattached. Eligible objects count toward the limit
   even when component creation is disabled. The caller detaches any old component first because
   this function does not release it. */
void __stdcall havok_object_attach(long object_index);

/* Attaches missing physics components to object_index and its descendants.
   Stops following a child list if it leads back to the starting parent, starting_parent_index. */
void __stdcall havok_object_attach_recursive(long starting_parent_index, long object_index);

/* Rebuilds the bodies with new flags in the same component slot. Only a component already in the world
   puts its new bodies back into the world. */
void __stdcall havok_object_rebuild_component(long object_index, dword flags);

/* Rebuilds the object's physics component on activation if the object was inactive
   when the component was last built. */
void __fastcall havok_object_on_activation(long object_index);

/* Rebuilds the bodies of a component that uses a physics model when a region's physics
   permutation index changes, including to or from NONE (no corresponding physics).
   A region can have several versions, called permutations, that share a physics index.
   previous holds each region's old model permutation index or NONE. */
void __fastcall havok_object_on_permutation_change(char const *previous, long object_index);

/* Returns true if it marks an object for deletion or rebuilds a client copy fixed in place.
   The eligible body with the longest constraint list wins. The first such body wins a tie.
   Searches the active islands, or the fixed island and then the inactive ones.
   Attempt 0 takes only objects on the garbage list (debris due for cleanup).
   Attempt 1 adds crates. Attempt 2 adds bipeds and vehicles without a controlling player.
   include_inactive_objects admits inactive objects too. include_client_copies admits client copies
   of objects that the host controls. excluded_component_index is spared, with NONE sparing none. */
bool __fastcall havok_evict_object(
	long attempt, bool search_active_islands, bool include_inactive_objects, bool include_client_copies,
	long excluded_component_index);

/* Tries to remove one object per visited active island with more than 24 pairs of dynamic bodies.
   The first eviction attempt with a candidate wins. Client copies are exempt.
   An island moved into an emptied slot misses this pass. */
void __fastcall havok_trim_crowded_islands();

/* Requests an update after physics for the entity's object or its outermost parent if active.
   The entity needs a component in the world. Even if the outermost object is inactive,
   the game tries to wake its attached units. */
void __fastcall havok_entity_request_late_update(hkEntity const *entity);

/* Wakes objects in a box sweep when a surface breaks. Bodies need a component
   and must pass the collision test against the world's fixed body.
   bounds gives the minimum and maximum for X, then Y, then Z. */
void __fastcall havok_wake_objects_in_bounds(real const *bounds);

/* Applies a push and spin to selected movable bodies on the root. Returns true if the selection
   includes the movable main body, writing the owner and both velocities even with both changes null.
   On failure the outputs stay untouched but other bodies can move.

   Both the hit object and the root need components. For an attached object with acceleration scale
   above 0.001, both changes are multiplied by the root's scale divided by the object's.
   An off-center push can turn a body. Rotation lock permits only a linear push.
   A hit on the root can select one body by model node (a part of the model's skeleton).
   The search takes the first valid node, then only higher indices at or below the requested one.
   The first node therefore wins if it already exceeds the request. With no node or no body found,
   the hit applies to all movable bodies. */
bool __stdcall havok_object_apply_impulse(
	long object_index, long node_index, point3f const *point, vector3f const *velocity_change,
	vector3f const *spin, long *owner_index_out, vector3f *linear_velocity_out, vector3f *angular_velocity_out);

/* Releases the physics world and its two listeners. The island listener leaves first.
   The overlap listener releases the world's reference to it when the world is destroyed.
   The game drops its own reference to the listener last. */
void __fastcall havok_world_dispose(void);

/* Requests wakeup for nonfixed bodies overlapping a box around the object.
   The box extends two contact margins beyond the object's radius on each side. */
void __fastcall havok_object_wake_neighbors(long object_index);

/* Returns true if the collision query reports penetration at the proposed position and
   orientation against a rigid body with an entity outside the excluded component.
   NONE excludes no component. Surfaces and shapes with user data from 0 through 16
   bypass the material test. Other shapes need a material exclusion code of 0xff (none). */
bool __fastcall havok_shape_has_contact(
	transform4x3f const *matrix, void *shape, long excluded_component, long filter);

/* Formats island and entity counts by activity, plus pool usage and component storage totals
   in kilobytes. Peaks are in bytes per component. havok_printf discards the text. The flags argument is unused. */
void __stdcall havok_report_statistics(long flags);

#endif
