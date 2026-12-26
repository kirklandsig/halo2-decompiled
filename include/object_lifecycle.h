/* Object storage, map changes and the order of a game tick. Moving platforms update before their riders.
   Cluster membership determines which objects stay active. */

#ifndef OBJECT_LIFECYCLE_H
#define OBJECT_LIFECYCLE_H

#include "base_definitions.h"

enum { k_object_capacity = 0x800 };

/* Flags in s_object_header_datum. */
enum
{
	k_object_header_active = 1,
	k_object_header_awake = 2,
	_object_header_late_update_bit = 2,
	k_object_header_late_update = 1 << _object_header_late_update_bit,
	k_object_header_deferred = 8,
	k_object_header_pending_deletion = 0x10,
	k_object_header_attached_this_tick = 0x20,
	_object_header_in_clusters_bit = 6,
	k_object_header_in_clusters = 1 << _object_header_in_clusters_bit,
	k_object_header_has_parent = 0x80,
	k_object_header_without_parent = 0xff & ~k_object_header_has_parent  /* mask for clearing the parent bit */
};

/* Activation uses object_flags. The rest bit belongs to rigid_body_flags. */
enum
{
	_object_always_active_bit = 1,
	_object_in_clusters_bit = 8,
	k_object_in_clusters_flag = 1 << _object_in_clusters_bit,
	_object_delete_on_deactivation_bit = 17,
	_object_physics_active_bit = 6,
	_object_physics_at_rest_bit = 8,
	k_object_physics_at_rest = 1 << _object_physics_at_rest_bit
};

struct s_record_pool;
struct s_loop_allocator;
struct s_object_type_definition;

/* The object and light partitions keep links in both directions between clusters and their occupants. */
struct s_cluster_partition
{
	long *cluster_first_data_references;  /* head link for each cluster, NONE if empty */
	s_record_pool *data_references;  /* links from clusters to occupants */
	s_record_pool *cluster_references;  /* links from occupants to clusters */
};

extern s_object_type_definition *g_object_type_list;
extern s_cluster_partition g_light_visibility_clusters;
extern s_loop_allocator *g_object_memory;

/* Shuts down the widget types and object types, then lets go of the object headers, the object memory and
   the cluster partitions. */
void objects_system_shut_down(void);

/* Tests the header's cluster against a bit vector. Always-active objects pass unconditionally.
   A machine may supply its own answer before the cluster test. */
bool __fastcall object_is_in_clusters(long object_index, dword const *clusters);

/* Empties the objects, their names and their partitions and resets the object globals for a new map. */
void objects_system_begin_map(void);

/* Frees every object and marks the object and light tables as not valid when a map ends. */
void objects_system_end_map(void);

/* Runs requested post-physics updates except those deferred until the end of the tick. Carriers go first so their
   motion is recorded before their riders update. Pending shots fire after both passes. */
void __fastcall objects_update_after_physics();

/* Updates every active and awake object in a tick, those that carry others first. Objects with deferred
   updates (new ones, and items and projectiles on a moving platform) wait for objects_finish_tick. */
void __fastcall objects_run_tick_updates();

/* Runs deferred updates for active, awake objects that are not marked for deletion. Pending shots fire
   before marked objects and their children are freed. Garbage collection comes last. */
void __fastcall objects_finish_tick();

/* Tests registered objects against the current cluster mask. Client copies can activate but never
   deactivate or get marked for deletion here. The callback ignores previous and count. */
void __stdcall objects_update_active_clusters(dword const *previous, dword const *current, long count);

/* Reports a biped's or vehicle's shot to nearby actors. The barrel supplies loudness. A loud shot
   (2) resets the timer even if unit_index is NONE. Priority also selects the AI stimulus (1 for gunfire). */
void __fastcall unit_report_weapon_noise(long unit_index, long loudness, long priority);

/* Reserves 2048 object headers, 1 MB for object data, the object globals and 640 scenario names.
   Creates separate cluster partitions for objects with and without collision. */
void objects_system_create();

#endif
