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

/* Sets whether the object and its shadow resist distance fading and the object uses
   a fixed detail level outside first person.
   This and the next two setters ignore an index of NONE. */
void object_set_never_fades(long object_index, bool never_fades);

/* Selects the shared scripted lights when true. When false, an attached object
   inherits its root's lighting, which can itself be scripted. */
void object_set_uses_scripted_lighting(long object_index, bool use_scripted_lighting);

/* Sets whether the object asks for every cluster of the map the next time it connects to the map. */
void object_set_in_all_clusters(long object_index, bool in_all_clusters);

/* Finds the object's map location and returns true if it has a cluster.
   Clusters are regions of the level. The leaves of the level's geometry tree belong to clusters.
   Tries the bounding sphere's center, then the first leaf the sphere touches.
   Only if the sphere touches no leaf does it try the object's position. */
bool __fastcall object_find_location(long object_index, s_location *location);

/* Sets the collision exclusion flag and refreshes any collidable cluster records.
   Ignores an index of NONE. */
void __fastcall object_set_collision_exclusion(long object_index, bool excluded);

/* Collects garbage on a script request, when memory runs low or when too many garbage objects are active.
   The last script request takes effect on the next call and can allow removal of visible objects.
   Low-memory collection can move surviving objects' data. */
void __fastcall objects_collect_garbage();

/* Lets the object's type adjust its node matrices if it has a render model and an animation graph. */
void __fastcall object_adjust_node_matrices(long object_index);

/* Requests resources and returns true if all model sections and applicable lighting are ready
   and the cache has finished each sound variation's first chunk, even with a short read.
   Ordinary textures can finish loading later. A definition of NONE is ready. */
bool __fastcall object_definition_request_with_bitmaps(long definition_index);

/* Returns true if the required resources other than bitmaps are ready. NONE is ready.
   Requests missing vertex colors and the first detail level of each model region's versions.
   Only checks the first chunk of each sound variation. A completed short read counts. */
bool __fastcall object_definition_request_without_bitmaps(long definition_index);

/* Reads the player, object and team that get credit for damage this object causes. */
void __fastcall object_get_owner(long object_index, s_damage_owner *owner);

/* Checks whether an object holds an animation state. */
bool __fastcall object_has_animation_state(long object_index);

/* Checks whether an object keeps the orientations of its nodes. */
bool __fastcall object_stores_pose(long object_index);

/* Marks the object's pool slot and returns true on its first visit this search. */
bool __fastcall object_mark_once(long object_index);

/* Gives a scenario object name to an object, when no other object bears it. */
void __fastcall object_claim_scenario_name(long object_index, short name_index);

/* Takes an object out of a chain of siblings that starts at the given link. */
void __fastcall object_sibling_list_unlink(long *list, long object_index);

/* Clears the object's scenario name and all matching entries unless its name is NONE. */
void __fastcall object_release_scenario_name(long object_index);

/* Sets up widgets (antennas, cloth and liquids) and attachment slots. Projectiles get no widgets.
   Failed widgets drop out, but failed attachments keep their slots.
   Beams, lens flares and liquid attachments get no instance here. */
void __fastcall object_widgets_and_attachments_new(long object_index);

/* Updates nodes and bounds for the object and its descendants, skipping child machines
   and their subtrees. Bipeds with frozen ragdolls keep their node matrices. */
void __stdcall object_refresh_nodes_and_bounds(long object_index);

/* Finds a live object by its placement identifier. Returns the last match in table order or NONE for an
   unset source or no match. identifier_words points to the first word of a whole s_placement_identifier.
   Only _placement_source_with_origin_bsp also compares the origin BSP, the level section where the object began. */
long __fastcall object_find_by_identifier(long const *identifier_words);

/* Reserves a header and clears size bytes. Returns the object index or NONE, releasing the header on failure. */
long __stdcall object_allocate(short size);

/* Releases the memory and the header of an object. */
void __stdcall object_free(long object_index);

/* Adds a cleared block and returns true on success. Aligns its offset within the object
   to 1 << alignment_bits bytes. Stores its byte size and offset at block_offset bytes.
   Zero size succeeds without allocating and sets the offset to NONE.
   After growth, reread the object pointer from the header. */
bool __fastcall object_memory_append(long object_index, long block_offset, short size, long alignment_bits);

/* Wakes the root and requests its post-physics update if active. The root is the topmost parent
   or the object itself if unattached. Even if the root is inactive, wakes sleeping bipeds,
   vehicles and creatures throughout the tree along with their ancestors. */
void __fastcall object_request_late_update(long object_index);

/* Returns true for a player-controlled biped or vehicle, its ancestors and descendants,
   and items it carries, even stowed, and their ancestors.
   PC campaigns with extra players also count a root unit kept for respawn and its attachments. */
bool __stdcall object_is_tied_to_player(long object_index);

/* Removes or adds lights, or both in that order, for the object and its descendants.
   Only the low bytes of remove, add and siblings count. Set siblings to include later siblings.
   A hidden object or one pending deletion ends the sibling walk. The same applies
   to ancestors unless parents_visible is true. */
void __stdcall object_relink_attached_lights(
	long object_index, long remove, long add, long siblings, bool parents_visible);

/* Copies available physics motion and updates nodes, bounds and lights throughout the subtree.
   Machines use physics for nodes only with active physics and a movable body.
   Other objects use the pose update. */
void __stdcall object_update_after_physics(long object_index);

/* Ticks awake objects before physics and returns true to keep the object and its ancestors awake.
   Skips the subtree if asleep (false) or awake but attached this tick (true).
   A pending post-physics update can keep the object awake even on false. */
bool __stdcall object_tick_before_physics(long object_index);

/* Releases lights and looping sounds, ends effects and detaches contrails.
   Particle effects stop emitting and finish later. Clears all slots and returns
   the object's flags with the attached-light and looping-sound bits cleared. */
dword __fastcall object_attachments_release(long object_index);

#endif
