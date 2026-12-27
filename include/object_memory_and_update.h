/* Allocates and frees objects, collects garbage and updates objects before and after physics.
   Object headers stay in place while their data can move. Also handles resource requests,
   map locations, object flags, names, owners and attachments. */

#ifndef OBJECT_MEMORY_AND_UPDATE_H
#define OBJECT_MEMORY_AND_UPDATE_H

#include "base_definitions.h"

/* An object without a shadow: the flag in its definition's flags_low and the bit in its own object_flags. */
enum
{
	k_definition_shadow_disabled = 1,
	_object_shadow_disabled_bit = 16,
	k_object_shadow_disabled = 1 << _object_shadow_disabled_bit
};

/* True values for remove and add in object_relink_attached_lights. */
enum
{
	k_remove_attached_lights = 1,
	k_add_attached_lights = 1
};

struct s_location;
struct s_damage_owner;

/* Turns an object's shadow off or on. A definition that disables shadows overrides a request
   to turn them back on. */
void object_set_shadow_disabled(long object_index, bool disabled);

/* Sets whether the object stays opaque at any distance and uses a fixed detail level.
   This and the next two setters ignore an index of NONE. */
void object_set_never_fades(long object_index, bool never_fades);

/* Selects the shared scripted lights when true and the object's usual lighting when false. */
void object_set_uses_scripted_lighting(long object_index, bool use_scripted_lighting);

/* Sets whether the object asks for every cluster of the map the next time it connects to the map. */
void object_set_in_all_clusters(long object_index, bool in_all_clusters);

/* Finds the object's map location and returns true if it has a cluster.
   Clusters are regions of the level. The leaves of the level's geometry tree belong to clusters.
   Tries the bounding sphere's center, then the first leaf the sphere touches.
   Only if the sphere touches no leaf does it try the object's position. */
bool __fastcall object_find_location(long object_index, s_location *location);

/* Sets the exclusion flag and refreshes the collision record. Ignores an index of NONE. */
void __fastcall object_set_collision_exclusion(long object_index, bool excluded);

/* Collects garbage on a script request, when memory runs low or when too many garbage objects
   are active. A script request takes effect the next time this function runs.
   Forced collection can remove visible objects. */
void __fastcall objects_collect_garbage();

/* Lets an object's type change its finished node matrices, when it has an animated model. */
void __fastcall object_adjust_node_matrices(long object_index);

/* Requests the definition's resources and returns true if all required resources, including
   lightmap bitmaps, are ready. Ordinary textures can finish loading later.
   A definition of NONE is ready. */
bool __fastcall object_definition_request_with_bitmaps(long definition_index);

/* Returns true if the required resources other than bitmaps are ready.
   For each version of each model part, only the first detail level must be ready.
   Requests missing geometry and vertex colors but only checks the cache for sounds.
   A definition of NONE is ready. */
bool __fastcall object_definition_request_without_bitmaps(long definition_index);

/* Reads the player, object and team that get credit for damage this object causes. */
void __fastcall object_get_owner(long object_index, s_damage_owner *owner);

/* Checks whether an object holds an animation state. */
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

/* Creates an object's widgets (antennas, cloth and liquids) and attachments.
   A projectile gets no widgets. */
void __fastcall object_widgets_and_attachments_new(long object_index);

/* Rebuilds nodes and bounds for the starting object and its descendants. A machine encountered as a child
   is skipped along with its entire subtree. */
void __stdcall object_refresh_nodes_and_bounds(long object_index);

/* Finds a live object by its placement identifier. Returns the last match in table order or NONE for an
   unset source or no match. identifier_words points to the first word of a whole s_placement_identifier.
   Only _placement_source_with_origin_bsp also compares the origin BSP, the level section where the object began. */
long __fastcall object_find_by_identifier(long const *identifier_words);

/* Reserves a header and clears size bytes. Returns the object index or NONE, releasing the header on failure. */
long __stdcall object_allocate(short size);

/* Releases the memory and the header of an object. */
void __stdcall object_free(long object_index);

/* Adds a cleared block and returns true on success. Aligns the block to 1 << alignment_bits bytes.
   Writes its byte size and offset at block_offset bytes into the object.
   A zero size writes offset NONE and succeeds without allocating. Returns false if growth fails.
   After growth read the object pointer again from the header. */
bool __fastcall object_memory_append(long object_index, long block_offset, short size, long alignment_bits);

/* Wakes the root object and requests its post-physics update if the root is active.
   The root is the topmost parent or the object itself if unattached.
   The walk to wake attached units runs even if the root is inactive. */
void __fastcall object_request_late_update(long object_index);

/* Returns true if the object or a descendant is a player-controlled biped or vehicle or an item
   carried by one, or if an ancestor is a player-controlled biped or vehicle.
   Carried items include stowed items.
   In the PC version a root unit kept for a campaign player also counts, along with everything
   attached to it. */
bool __stdcall object_is_tied_to_player(long object_index);

/* Removes or adds lights, or does both in that order, for this object and its children.
   The low byte of siblings must be nonzero to include following siblings.
   parents_visible skips ancestor tests. A hidden object or one pending deletion ends the walk
   at that level, skipping the remaining siblings too. */
void __stdcall object_relink_attached_lights(
	long object_index, long remove, long add, long siblings, bool parents_visible);

/* Copies motion from physics and updates nodes, bounds, lights and children. A machine with an active
   movable body can take its node matrices directly from physics. */
void __stdcall object_update_after_physics(long object_index);

/* Ticks awake objects and their children before physics and returns true to keep the parent awake.
   A sleeping object returns false without work. An awake object attached this tick skips the work
   and returns true. A pending post-physics update can keep the object awake even when it returns false. */
bool __stdcall object_tick_before_physics(long object_index);

/* Releases an object's attached lights and looping sounds, finishes its effects and cuts loose
   its contrails. Returns the object's flags. */
dword __fastcall object_attachments_release(long object_index);

#endif
