/* The functions by which scripts set an object's flags: its shadow, fading, lighting and place in the map. */

#ifndef OBJECT_MEMORY_AND_UPDATE_H
#define OBJECT_MEMORY_AND_UPDATE_H

#include "base_definitions.h"

enum
{
	k_definition_shadow_disabled = 1,
	k_object_shadow_disabled = 0x10000
};

void object_set_shadow_disabled(long object_index, bool disabled);
void object_set_never_fades(long object_index, bool flag);
void object_set_uses_scripted_lighting(long object_index, bool flag);
void object_set_in_all_clusters(long object_index, bool flag);

struct s_location;
struct s_damage_owner;

/* Tries the sphere center, then the first leaf touched by the sphere. Only if no leaf is touched does it
   try the object's position. Returns true if the location has a cluster. */
bool __fastcall object_find_location(long object_index, s_location *location);

/* Sets a flag by which collision tests that ask for it leave the object out. */
void __fastcall object_set_collision_exclusion(long object_index, bool flag);

/* Forced and ordinary script requests select levels 0 and 1. */
void __fastcall objects_collect_garbage();

/* Lets an object's type change its finished node matrices, when it has an animated model. */
void __fastcall object_adjust_node_matrices(long object_index);

/* Includes lightmap bitmaps in the readiness check. Ordinary textures are predicted without waiting. */
bool __fastcall object_definition_request_with_bitmaps(long definition_index);

/* Requests the resources an object definition will need, but no bitmaps. Returns whether all are loaded. */
bool __fastcall object_definition_request_without_bitmaps(long definition_index);

/* Reads the player, object and team that own an object. */
void __fastcall object_get_owner(long object_index, s_damage_owner *owner);

bool __fastcall object_has_animation_state(long object_index);

/* Checks whether an object keeps the orientations of its nodes. */
bool __fastcall object_stores_pose(long object_index);

/* Marks an object as seen in the current search; returns true only the first time. */
bool __fastcall object_mark_once(long object_index);

/* Gives a scenario object name to an object, when no other object bears it. */
void __fastcall object_claim_scenario_name(long object_index, short name_index);

/* Takes an object out of a chain of siblings that starts at the given link. */
void __fastcall object_sibling_list_unlink(long *list, long object_index);

/* Takes the scenario object name away from an object. */
void __fastcall object_release_scenario_name(long object_index);

/* Creates the widgets and the attachments of an object. A projectile gets no widgets. */
void __fastcall object_widgets_and_attachments_new(long object_index);

/* Rebuilds nodes and bounds for the starting object and its descendants. A machine encountered as a child
   is skipped along with its entire subtree. */
void __stdcall object_refresh_nodes_and_bounds(long object_index);

/* Finds the object placed in the scenario with the given identifier, the last one if several match, or -1. */
long __fastcall object_find_by_identifier(long const *unique_id);

/* Allocates a header and zeroes the requested bytes. Failure releases any new header and returns -1. */
long __stdcall object_allocate(short size);

/* Releases the memory and the header of an object. */
void __stdcall object_free(long object_index);

/* Adds a cleared block to the end of an object's memory and stores its size and offset in the object, at
   block_offset. The object may move in memory. A block of size 0 takes no memory and gets the offset
   -1. */
bool __fastcall object_memory_append(long object_index, long block_offset, short size, long alignment_bits);

/* Requests a post-physics update and wakes the root if it is active. The walk to wake attached units runs
   even if the root is inactive. */
void __fastcall object_request_late_update(long object_index);

/* Checks the object and its descendants for a player-controlled biped or vehicle or an item held by a
   player. For ancestors, only player-controlled bipeds and vehicles count. */
bool __stdcall object_is_tied_to_player(long object_index);

/* Takes the lights attached to an object and its children out of the map, or puts them in, or both. */
void __stdcall object_relink_attached_lights(
	long object_index, long remove, long add, long siblings, bool own_flags);

/* Copies motion from physics when available and updates bounds, lights and children. Most objects rebuild
   nodes from their pose. Machines update nodes here only with active physics and bit 15 set in the
   component flags. */
void __stdcall object_update_after_physics(long object_index);

/* Ticks awake objects and their children. An object attached this tick (flag 0x20) skips the work and
   returns true. A false result normally puts the object to sleep, but a pending post-physics update
   keeps it awake. */
bool __stdcall object_tick_before_physics(long object_index);

/* Releases an object's attached lights, looping sounds and effects, and cuts loose its contrails. Returns
   the object's flags. */
dword __fastcall object_attachments_release(long object_index);

#endif
