/* Object storage, map changes and the order of a game tick. Moving platforms update before their riders.
   A level is divided into clusters, regions joined by portals. An object's own cluster normally determines
   whether it stays active. Always-active objects pass the test, and machines can supply their own answer.
   The object system also reports shots to the AI and records the time of the last loud shot. */

#ifndef OBJECT_LIFECYCLE_H
#define OBJECT_LIFECYCLE_H

#include "base_definitions.h"

enum { k_object_capacity = 0x800 };

/* Flags in s_object_header_datum. */
enum
{
	k_object_header_active = 1,
	k_object_header_awake = 2,  /* cleared when a tick leaves the object nothing to do */
	_object_header_late_update_bit = 2,
	k_object_header_late_update = 1 << _object_header_late_update_bit,  /* wants an update after physics */
	k_object_header_deferred = 8,  /* waits for objects_finish_tick */
	k_object_header_pending_deletion = 0x10,  /* freed by objects_finish_tick */
	k_object_header_attached_this_tick = 0x20,  /* skips the update before physics until objects_finish_tick clears this bit */
	_object_header_in_clusters_bit = 6,
	/* Registered by object_add_to_clusters, active or inactive, even without cluster links */
	k_object_header_in_clusters = 1 << _object_header_in_clusters_bit,
	k_object_header_has_parent = 0x80,
	k_object_header_without_parent = 0xff & ~k_object_header_has_parent  /* mask for clearing the parent bit */
};

/* Bits of two flag fields in s_object_common_datum. */
enum
{
	/* in object_flags */
	_object_always_active_bit = 1,
	_object_in_clusters_bit = 8,  /* set and cleared together with k_object_header_in_clusters */
	k_object_in_clusters_flag = 1 << _object_in_clusters_bit,
	_object_delete_on_deactivation_bit = 17,

	/* in rigid_body_flags */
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
   the cluster partitions. Widgets are antennas, cloth and liquids attached to objects. */
void objects_system_shut_down(void);

/* Returns true if the object counts as being inside the given set of clusters.
   Always-active objects pass unconditionally. A machine can supply its own answer.
   Otherwise the object's own cluster must be set in clusters, which has one bit per cluster. */
bool __fastcall object_is_in_clusters(long object_index, dword const *clusters);

/* Empties the objects, their names and their partitions and resets the object globals for a new map. */
void objects_system_begin_map(void);

/* Frees every object and marks the object and light tables as not valid when a map ends. */
void objects_system_end_map(void);

/* Runs requested post-physics updates except those deferred until the end of the tick. Carriers go first so their
   motion is recorded before their riders update. Pending shots fire after both passes. */
void __fastcall objects_update_after_physics();

/* Runs the object updates before physics, starting with objects that carry others.
   The main pass visits active, awake objects. Each object also visits its awake children.
   A child attached this tick skips the update. Objects with deferred updates (new ones,
   and items and projectiles on a moving platform) wait for objects_finish_tick. */
void __fastcall objects_run_tick_updates();

/* Runs deferred updates for active, awake objects that are not marked for deletion. Pending shots fire
   before marked objects and their remaining children are freed. A distributed client first detaches
   children whose state is sent separately over the network. Each has its own replication entity,
   so freeing the parent leaves the child alive. Garbage collection comes last. */
void __fastcall objects_finish_tick();

/* Makes objects active or inactive after the set of active clusters changes. Checks each object entered in
   the map's clusters by calling object_is_in_clusters with the current set.
   An inactive object that passes becomes active if it has a cluster and no parent.
   Active objects that fail become inactive or get marked for deletion.
   On a distributed client, objects with a replication entity can activate but never deactivate
   or get marked for deletion here.
   The callback ignores previous and count. */
void __stdcall objects_update_active_clusters(dword const *previous, dword const *current, long count);

/* Reports a biped's or vehicle's shot to nearby actors. The barrel supplies loudness. A loud shot (2) also
   sets last_loud_shot_time to the current tick, even if unit_index is NONE. The AI ignores reports of equal
   or lower priority until more than a second passes since the unit's last accepted report.
   Priority also selects the AI stimulus (1 for gunfire). */
void __fastcall unit_report_weapon_noise(long unit_index, long loudness, long priority);

/* Sets up the object system, including the widget types, object types and light pool.
   Reserves 2048 object headers, 1 MB for object data, the object globals and 640 scenario names.
   Creates separate cluster partitions for objects with and without collision. */
void objects_system_create();

#endif
