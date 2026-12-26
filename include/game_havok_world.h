/* How objects enter and leave the physics world, wake their neighbors and respond to motion and impacts.
   A physics component links an object to its rigid bodies in Havok, the physics library.
   The world can evict objects when memory runs low or too many bodies collide. */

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

/* The game reserves the object counter and the storage for components and impacts before the first
   structure begins simulation. */
void havok_allocate_simulation_resources(void);

/* Releases the physics memory with the components and impacts. The overflow pools give back their borrowed
   memory before the main allocation is released. */
void havok_release_simulation_resources(void);

/* Tells whether there is room for the physics of one more object of this definition. Only bipeds, vehicles,
   machines, crates and creatures need a free component slot. While components are disabled, the game limits
   those objects to 512. Other types always pass. */
bool __fastcall havok_object_type_can_have_component(long definition_index);

/* Notes that an object became active because its cluster, a region of the map, did: sets bit 0 on the islands
   of its bodies. An island is a group of bodies that Havok wakes and puts to sleep together. The first
   change on an island each tick clears the previous tick's flags. */
void __fastcall havok_component_mark_islands_cluster_entered(long component_index);

/* An object leaving the active clusters sets bit 1. An island can record both changes in one tick. */
void __fastcall havok_component_mark_islands_cluster_exited(long component_index);

/* True in the tick of a full component rebuild and the next three ticks, when collision damage is skipped. */
bool __fastcall havok_is_rebuild_recent(void);

/* Returns the child key just below the first level shape or wrapper in the parent chain, or NONE. */
long __fastcall havok_cd_body_shape_key_get(s_havok_cd_body const *body);

/* Deletes the object's physics component, if it has one, and takes the object out of the count of objects with
   physics. Deleting the component already clears its owner's count flag. The flag is tested once more for
   objects counted while components were disabled, which have no component. */
void __fastcall havok_object_detach(long object_index);

/* Builds the object's physics component and adds it to the world if the object's physics is active. The caller
   detaches any old component first, since this function does not release it. The object's root must be in a
   cluster and the object clear of the deletion flag (0x10). Such objects count toward the limit even while
   component creation is disabled. */
void __stdcall havok_object_attach(long object_index);

/* The walk attaches missing components to each object and its children. It stops following a child list if
   the list leads back to the starting parent. */
void __stdcall havok_object_attach_recursive(long parent_index, long object_index);

/* Rebuilds the bodies with new flags in the same component slot. Only a component already in the world
   puts its new bodies back into the world. */
void __stdcall havok_object_rebuild_component(long object_index, dword flags);

/* Activation rebuilds a component that was created while its object was inactive. */
void __fastcall havok_object_on_activation(long object_index);

/* previous holds the old permutation index of each model region, or NONE.
   Rebuilds the bodies only if a region's physics permutation changes. */
void __fastcall havok_object_on_permutation_change(char const *previous, long object_index);

/* Evicts the object whose body has the longest constraint list among the objects admitted. The first such body
   wins a tie. Searches the active islands, or the fixed island and then the inactive ones. These rules admit
   an object: attempt 0 takes only objects on the garbage list (debris due for cleanup), 1 adds crates and
   2 adds units without a controlling player. any_object admits inactive objects too, and include_client_copies
   the client copies of objects that the host controls. excluded_component_index is spared, with NONE sparing none.
   Returns true on eviction. A client copy is rebuilt fixed in place, any other object is marked for deletion. */
bool __fastcall havok_evict_object(
	long attempt, bool search_active_islands, bool any_object, bool include_client_copies,
	long excluded_component_index);

/* An active island with more than 24 pairs of dynamic bodies can lose one object per pass. The first
   attempt with a candidate wins, and client copies are exempt. */
void __fastcall havok_trim_crowded_islands();

/* Requests a late update of the object that the entity belongs to. The entity must have a component. Only
   components in the world need the update. */
void __fastcall havok_entity_request_late_update(hkEntity const *entity);

/* When a surface breaks, the game sweeps a box between its two corners to wake nearby objects. The bounds
   hold a minimum and maximum for X, then Y, then Z. */
void __fastcall havok_wake_objects_in_bounds(real const *bounds);

/* Applies a hit's impulse and spin to the bodies of the hit object's root, the outermost object it is attached to.
   Both the hit object and its root need components. The impulse and spin vectors are optional. If the hit
   object is itself the root, a matching node selects one body. Otherwise the change reaches all movable root bodies.
   A world point lets impulse turn the body. Rotation lock makes impulse linear and skips spin.
   Returns true and writes the owner and both velocities if the selected movable bodies include the main body. */
bool __stdcall havok_object_apply_impulse(
	long object_index, long node_index, point3f const *point, vector3f const *impulse,
	vector3f const *spin, long *result_object, vector3f *linear, vector3f *angular);

/* Releases the physics world and its two listeners. The island listener leaves first. The overlap listener keeps
   a reference until it receives the world destruction event, so the game drops its own reference last. */
void __fastcall havok_world_dispose(void);

/* Wake each movable body overlapping a temporary box around the object. The box extends two contact
   margins beyond the object's radius in each direction. */
void __fastcall havok_object_wake_neighbors(long object_index);

/* Test a shape at a proposed position and orientation. The query ignores the excluded component and shapes
   whose materials carry a contact exclusion code. NONE excludes no component. */
bool __fastcall havok_shape_has_contact(
	transform4x3f const *matrix, void *shape, long excluded_component, long filter);

/* Formats entity counts by activity, pool usage and component storage totals in kilobytes.
   Peaks are in bytes per component. havok_printf discards the text. The flags argument is unused. */
void __stdcall havok_report_statistics(long flags);

#endif
