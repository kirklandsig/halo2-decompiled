/* How objects enter and leave the physics world, wake their neighbors and respond to motion and impacts.
   A physics component links an object to its rigid bodies in the physics library.
   Fixed bodies stay in place. The game sets the motion of keyframed bodies.
   The velocity and impulse routines treat only the remaining bodies as movable.
   The world can evict objects when memory runs low or too many pairs of bodies overlap.
   physlib_report_statistics formats the world's activity and memory counts.
   Start at physlib_object_attach, which gives an object its physics component. */

#ifndef GAME_PHYSLIB_WORLD_H
#define GAME_PHYSLIB_WORLD_H

#include "base_definitions.h"
#include "real_math_types.h"

class c_physlib_entity_view;
class c_physlib_game_world;
struct s_physlib_collision_body;

extern void *g_physlib_memory_block;  /* the memory behind the physics library's allocators */
extern c_physlib_game_world *g_physics_simulation_world;  /* the world that all bodies are simulated in */
extern long g_physlib_world_entity_count;  /* rigid bodies the game adds, excluding the world's own fixed body */
extern short g_physlib_entity_iteration_depth;  /* how many walks over the bodies of the islands are under way */

/* Sets an object's velocities. linear and angular point to vector3f values, and a null pointer leaves that
   velocity alone. Sets movable bodies only, and only the main body of a vehicle. Rotation lock blocks angular changes.
   With force set, sleeping components also take the change and wake if they are in the world. */
void __fastcall physlib_object_set_velocity(long object_index, void *linear, void *angular, bool force);

/* Allocates the physics simulation's memory before the first level section begins simulation.
   Reserves the object counter and storage for components and impacts. Sets up the physics library's
   memory block and scratch pool. */
void physlib_allocate_simulation_resources(void);

/* Releases the physics memory with the components and impacts. The overflow pools give back their borrowed
   memory before the main allocation is released. */
void physlib_release_simulation_resources(void);

/* Tells whether there is room for the physics of one more object of this definition. Only bipeds, vehicles,
   machines, crates and creatures need a free component slot. While components are disabled, the game limits
   those objects to 512. Other types always pass. */
bool __fastcall physlib_object_type_can_have_component(long definition_index);

/* Marks the islands of a component's bodies as entered by an active cluster. An island groups bodies that wake
   and sleep together, and a cluster is a region of the map. The caller marks them when the object passes the test
   against the current set of active clusters and is asked to become active. An attached object can stay inactive
   despite the request. The mark is k_physlib_cluster_entered_flag in the island's cluster_change_flags. The first
   cluster change on each island each tick clears its old cluster flags. */
void __fastcall physlib_component_mark_islands_cluster_entered(long component_index);

/* Marks the islands of a component's bodies after its object failed the active cluster test and was made
   inactive. The mark is k_physlib_cluster_exited_flag in the island's cluster_change_flags.
   An island can record both entry and exit in one tick. */
void __fastcall physlib_component_mark_islands_cluster_exited(long component_index);

/* Returns true during the tick of a full component rebuild and the next three ticks.
   The game skips collision damage during these ticks. */
bool __fastcall physlib_is_rebuild_recent(void);

/* Returns the key of the child shape directly below the nearest ancestor marked as the level's
   collision shape or its wrapper. Searches upward from the hit body and returns NONE if no ancestor
   has that marker. */
long __fastcall physlib_collision_body_shape_key_get(s_physlib_collision_body const *body);

/* Deletes the object's physics component, if it has one, and takes the object out of the count of objects with
   physics. Deleting the component already clears its owner's count flag. The flag is tested once more for
   objects counted while components were disabled, which have no component. */
void __fastcall physlib_object_detach(long object_index);

/* Builds the object's physics component and adds it to the world if the object's physics is active.
   Only bipeds, vehicles, machines, crates and creatures qualify. The object's root must be in a cluster
   and the object must not wait for deletion. The root is the outermost parent
   or the object itself if unattached. Eligible objects count toward the limit
   even when component creation is disabled. The caller detaches any old component first because
   this function does not release it. */
void __stdcall physlib_object_attach(long object_index);

/* Attaches missing physics components to object_index and its descendants.
   Stops following a child list if it leads back to the starting parent, starting_parent_index. */
void __stdcall physlib_object_attach_recursive(long starting_parent_index, long object_index);

/* Rebuilds the bodies in the same component slot. flags replaces the component's flags before the build
   (the constants for them stand in physlib_components.h). Callers pass 0, or k_physlib_component_phantoms_active_flag
   to keep its phantoms on, the volumes that track what overlaps them. Only a component already in the world puts
   its new bodies back into the world. */
void __stdcall physlib_object_rebuild_component(long object_index, dword flags);

/* Rebuilds the object's physics component on activation if the object was inactive
   when the component was last built. */
void __fastcall physlib_object_on_activation(long object_index);

/* Rebuilds the bodies of a component that uses a physics model when a region's physics
   permutation index changes, including to or from NONE (no corresponding physics).
   A region can have several versions, called permutations, that share a physics index.
   previous holds each region's old model permutation index or NONE. */
void __fastcall physlib_object_on_permutation_change(char const *previous, long object_index);

/* Evicts one object to make room in the physics world. The object loses its component and is marked for
   deletion, but a client copy is only rebuilt fixed in place. Returns true in both cases and false if no
   object qualifies.
   The eligible body with the longest constraint list wins. The first such body wins a tie.
   Searches the active islands, or the fixed island and then the inactive ones.
   Attempt 0 takes only objects on the garbage list (debris due for cleanup).
   Attempt 1 adds crates. Attempt 2 adds bipeds and vehicles without a controlling player.
   include_inactive_objects admits inactive objects too. include_client_copies admits client copies
   of objects that the host controls. excluded_component_index is spared, with NONE sparing none. */
bool __fastcall physlib_evict_object(
	long attempt, bool search_active_islands, bool include_inactive_objects, bool include_client_copies,
	long excluded_component_index);

/* Tries to remove one object per visited active island with more than 24 recorded pairs of movable bodies
   whose bounding boxes overlap. Looks on that island for the kinds of object that attempts 0, 1 and 2 of
   physlib_evict_object admit, and stops at the first attempt with a candidate. Client copies are exempt.
   An island moved into an emptied slot misses this pass. */
void __fastcall physlib_trim_crowded_islands();

/* Requests an update after physics for the outermost parent of the entity's object, or for the object itself
   if unattached. If that one is inactive, it gets no update.
   The entity needs a component in the world. Even if the outermost object is inactive,
   the game tries to wake its attached units. */
void __fastcall physlib_entity_request_late_update(c_physlib_entity_view const *entity);

/* Wakes the objects at a surface that breaks, so that those resting on it can fall.
   bounds is the box of the surface, with the minimum and maximum for X, then Y, then Z.
   The search moves the center of a box of that size from the minimum corner to the maximum corner,
   so it also reaches past the surface's box. Bodies need a component
   and must pass the collision test against the world's fixed body. */
void __fastcall physlib_wake_objects_in_bounds(real const *bounds);

/* Applies a push and spin to selected movable bodies on the root. Returns true if the selection
   includes the movable main body, writing the owner and both velocities even with both changes null.
   On failure the outputs stay untouched but other bodies can move.

   Both the hit object and the root need components. For an attached object with acceleration scale
   above 0.001, both changes are multiplied by the root's scale divided by the object's.
   The point is in world coordinates. An off-center push can turn a body. Rotation lock permits only a linear push.
   A hit on the root can select one body by model node (a part of the model's skeleton).
   The search takes the first valid node, then only higher indices at or below the requested one.
   The first node therefore wins if it already exceeds the request. With no node or no body found,
   the hit applies to all movable bodies. */
bool __stdcall physlib_object_apply_impulse(
	long object_index, long node_index, point3f const *point, vector3f const *velocity_change,
	vector3f const *spin, long *owner_index_out, vector3f *linear_velocity_out, vector3f *angular_velocity_out);

/* Releases the physics world and its two listeners. The island listener leaves first.
   The overlap listener releases the world's reference to it when the world is destroyed.
   The game drops its own reference to the listener last. */
void __fastcall physlib_world_dispose(void);

/* Requests wakeup for nonfixed bodies overlapping a box around the object.
   The box extends two contact margins beyond the object's radius on each side. */
void __fastcall physlib_object_wake_neighbors(long object_index);

/* Returns true if the collision query reports penetration at the proposed position and
   orientation against a rigid body with an entity outside the excluded component.
   NONE excludes no component. Surfaces and shapes with user data from 0 through 16
   bypass the material test. Other shapes need a material exclusion code of 0xff (none).
   filter is the shape's own collision filter key for the query. */
bool __fastcall physlib_shape_has_contact(
	transform4x3f const *matrix, void *shape, long excluded_component, long filter);

/* Formats island and entity counts by activity, plus pool usage and component storage totals
   in kilobytes. Peaks are in bytes per component. physlib_printf discards the text. The flags argument is unused. */
void __stdcall physlib_report_statistics(long flags);

#endif
