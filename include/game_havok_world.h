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

/* Allocates the physics simulation's memory before the first structure begins simulation.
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

/* Notes that an object became active because its cluster, a region of the map, did: sets bit 0 on the islands
   of its bodies. An island is a group of bodies that Havok wakes and puts to sleep together. The first
   change on an island each tick clears the previous tick's flags. */
void __fastcall havok_component_mark_islands_cluster_entered(long component_index);

/* Records that the object leaves the active clusters. Sets bit 1 on the islands of its bodies.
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
   and the object must be clear of the deletion flag (0x10). Eligible objects count toward the limit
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

/* Rebuilds the bodies only if a model region switches to a different set of physics shapes.
   Each region can have several versions, called permutations. previous holds the old permutation
   index of each region, or NONE. */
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

/* Tries to remove one object per pass from each active island with more than 24 pairs of dynamic bodies.
   The first eviction attempt with a candidate wins. Client copies are exempt. */
void __fastcall havok_trim_crowded_islands();

/* Requests an update after physics for the entity's object or, if attached, its outermost parent.
   The entity must have a component. Only components in the world need the update. */
void __fastcall havok_entity_request_late_update(hkEntity const *entity);

/* Wakes nearby objects by sweeping a box between the two corners given by bounds.
   The game uses this when a surface breaks. The bounds hold a minimum and maximum for X, then Y, then Z. */
void __fastcall havok_wake_objects_in_bounds(real const *bounds);

/* Applies a hit to the root object's bodies and returns true if the hit reaches its movable main body.
   Other bodies can move even on failure. On success, writes the owner and both velocities.
   The root is the outermost object the hit object is attached to. Both objects need components.
   The change in linear velocity and the spin are optional.
   If the hit object is itself the root, a matching node selects one body. Otherwise the change reaches
   all movable root bodies. A world point lets the push turn the body. Rotation lock keeps the change
   linear and skips spin. */
bool __stdcall havok_object_apply_impulse(
	long object_index, long node_index, point3f const *point, vector3f const *velocity_change,
	vector3f const *spin, long *result_object, vector3f *linear, vector3f *angular);

/* Releases the physics world and its two listeners. The island listener leaves first. The overlap listener keeps
   a reference until it receives the world destruction event, so the game drops its own reference last. */
void __fastcall havok_world_dispose(void);

/* Wake each movable body overlapping a temporary box around the object. The box extends two contact
   margins beyond the object's radius in each direction. */
void __fastcall havok_object_wake_neighbors(long object_index);

/* Returns true if the shape at the proposed position and orientation makes contact with another shape
   that passes the collision filter. The query ignores the excluded component and shapes whose materials
   carry a contact exclusion code. NONE excludes no component. */
bool __fastcall havok_shape_has_contact(
	transform4x3f const *matrix, void *shape, long excluded_component, long filter);

/* Formats entity counts by activity, pool usage and component storage totals in kilobytes.
   Peaks are in bytes per component. havok_printf discards the text. The flags argument is unused. */
void __stdcall havok_report_statistics(long flags);

#endif
