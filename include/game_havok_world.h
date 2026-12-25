#ifndef GAME_HAVOK_WORLD_H
#define GAME_HAVOK_WORLD_H

#include "base_definitions.h"
#include "real_math_types.h"

class hkEntity;
class hkWorld;
struct s_havok_cd_body;

/* Vehicles use only the main body. */
void __fastcall havok_object_set_velocity(long object_index, void *linear, void *angular, bool force);

/* The game reserves the object counter and the storage for components and impacts before the first
   structure begins simulation. */
void havok_allocate_simulation_resources(void);

/* The overflow pools give back their borrowed memory before the main allocation is released. */
void havok_release_simulation_resources(void);

/* Only bipeds, vehicles, machines, crates and creatures need a free component slot. While components are
   disabled, the game limits those objects to 512. Other types always pass. */
bool __fastcall havok_object_type_can_have_component(long definition_index);

/* When a cluster becomes active, each newly active object sets bit 0 on its bodies' islands. The first
   change on an island each tick clears the previous tick's flags. */
void __fastcall havok_component_mark_islands_cluster_entered(long component_index);

/* An object leaving the active clusters sets bit 1. An island can record both changes in one tick. */
void __fastcall havok_component_mark_islands_cluster_exited(long component_index);

/* Collision damage skips the tick of a full component rebuild and the next three ticks. */
bool __fastcall havok_is_rebuild_recent(void);

long __fastcall havok_cd_body_shape_key_get(s_havok_cd_body const *body);

/* Deleting the component clears its owner's count flag. The separate test also covers objects counted
   while components were disabled. */
void __fastcall havok_object_detach(long object_index);

/* An object needs a root in a cluster and must be clear of the deletion flag (0x10). Eligible objects
   count toward the limit even while component creation is disabled. */
void __stdcall havok_object_attach(long object_index);

/* The walk attaches missing components to each object and its children. It stops following a child list if
   the list leads back to the starting parent. */
void __stdcall havok_object_attach_recursive(long parent_index, long object_index);

void __stdcall havok_object_rebuild_component(long object_index, dword flags);

/* Activation rebuilds a component that was created while its object was inactive. */
void __fastcall havok_object_on_activation(long object_index);

/* Two model permutations can share a physics region. Only a change in that region requires new bodies. */
void __fastcall havok_object_on_permutation_change(char const *variants, long object_index);

/* The eligible entity with the highest priority wins. */
bool __fastcall havok_evict_object(
	long attempt, bool search_active_islands, bool any_object, bool include_client_copies, long excluded_component_index);

/* An active island with more than 24 pairs of dynamic bodies can lose one object per pass. The first
   attempt with a candidate wins, and client copies are exempt. */
void __fastcall havok_trim_crowded_islands();

/* The entity must have a component. Only components in the world need a late object update. */
void __fastcall havok_entity_request_late_update(hkEntity const *entity);

/* When a surface breaks, the game sweeps a box between its two corners to wake nearby objects. The bounds
   hold a minimum and maximum for X, then Y, then Z. */
void __fastcall havok_wake_objects_in_bounds(real const *bounds);

/* Both the hit object and its root need components. */
bool __stdcall havok_object_apply_impulse(
	long object_index, long node_index, point3f const *point, vector3f const *change_a,
	vector3f const *change_b, long *result_object, vector3f *linear, vector3f *angular);

/* The island listener leaves first. The overlap listener keeps a reference until it receives the world
   destruction event, so the game drops its own reference last. */
void __fastcall havok_world_dispose(void);

/* Wake each movable body overlapping a temporary box around the object. The box extends two contact
   margins beyond the object's radius in each direction. */
void __fastcall havok_object_wake_neighbors(long object_index);

/* Test a shape at a proposed position and orientation. The query ignores the excluded component and shapes
   whose materials carry a contact exclusion code. NONE excludes no component. */
bool __fastcall havok_shape_has_contact(
	transform4x3f const *matrix, void *shape, long excluded_component, long filter);

/* The report counts active, inactive and fixed entities separately. */
void __stdcall havok_report_statistics(long flags);

extern void *g_havok_memory_block;
extern hkWorld *g_physics_simulation_world;
extern long g_havok_world_entity_count;
extern short g_havok_entity_iteration_depth;

#endif
