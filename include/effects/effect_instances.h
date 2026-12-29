/* These functions start, update, draw and end effects on objects, at given markers or at impacts.
   The effect's tag holds its settings and the events it plays in order. A marker gives a position
   and direction. See effects.h for s_effect_marker and s_effect_parameters. */

#ifndef EFFECT_INSTANCES_H
#define EFFECT_INSTANCES_H

#include "base_definitions.h"

enum { k_impact_marker_count = 6 };

/* This creation mode sets k_force_effect_creation in s_effect_parameters.flags. */
enum { _effect_mode_force_creation = 1 };

union point3f;
union vector3f;
struct s_effect_marker;
struct s_effect_parameters;
struct s_effect_owner;
struct transform4x3f;

/* A script switch lets effects on long-dead bipeds use their own set of parts. */
extern bool g_effect_dead_biped_parts_enabled;

/* Allocates the pools of effects and effect locations, and those of the particle systems. */
void effects_pools_allocate(void);

/* Forgets the pools of the effects and of the particle systems. */
void effects_dispose(void);

/* Empties the effect and particle pools and marks them as usable for a new map. */
void effects_pools_make_valid(void);

/* Marks all six pools invalid without clearing their contents. */
void effects_dispose_from_old_map(void);

/* Deletes every effect and empties the pools of the particle systems. */
void __fastcall effects_delete_all(void);

/* Updates the clusters (regions of the level) of effects and their particle systems when a section
   of the level begins. An attached effect takes its object's location. If the object is missing,
   this update deletes the effect. A free effect is deleted
   unless its first nonempty marker list yields a marker outside the first-person weapon view
   and the first such marker lies in a cluster. */
void effects_update_locations(void);

/* Writes k_impact_marker_count markers at point facing the normal, incoming direction, reverse,
   reflection, down and up. After reflection, normalizes only the incoming direction, and only
   if its length is at least 0.0001. */
void __fastcall effect_markers_from_impact(
	point3f const *point, vector3f const *direction, s_effect_marker *markers, vector3f const *normal);

/* Resets the data for a new effect, then sets its tag and markers. A creation_mode of
   _effect_mode_force_creation skips the range test and permits deterministic tags. These use
   a random seed shared across machines for event delays, durations and skipping. */
void __fastcall effect_parameters_set_markers(
	s_effect_parameters *parameters, long tag_index, long marker_count, s_effect_marker *markers,
	long creation_mode);

/* Pauses effects driven by object functions (named values that set the scales) and starts finishing others.
   Stops the looping sound and hides liquids. A paused effect can end if ends_when_inactive is set.
   On resume it restarts at the first event or starts finishing if finishes_on_resume is set.
   A missing effect has no effect on the game. */
void __fastcall effect_pause_or_finish(long effect_index, bool finishes_on_resume);

/* Starts finishing an effect. Returns true if it is missing or deleted for lack of particle systems.
   Otherwise stops emission on its listed systems and returns false. Children can still emit.
   The effect dies with its last system unless restarted. */
bool __fastcall effect_finish(long effect_index);

/* Tells whether the effect's table of particle systems has a free slot. */
bool __fastcall effect_has_free_particle_system_slot(long effect_index);

/* Enters a particle system in the first free slot of the effect's table. definition_address is that of its
   s_effect_particle_system_definition. Does nothing when the table is full. */
void __fastcall effect_new_slot_for_particle_system(long effect_index, long definition_address, long particle_system_index);

/* Frees the slot of a particle system in the effect's table. */
void __fastcall effect_remove_particle_system_slot(long effect_index, long particle_system_index);

/* Takes a particle system off an effect's list and out of its table. */
void __fastcall effect_remove_particle_system(long effect_index, long particle_system_index);

/* Tells whether the effect is on the unit of the player with the given user index. */
bool __fastcall effect_is_on_user_unit(long effect_index, long user_index);

/* Creates an effect and returns its index, or NONE if creation fails or the first update deletes it.
   Tags that request lighting reuse the colors in parameters if colors_set is true. Otherwise they
   save any colors found there for later effects and set colors_set. */
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters);

/* Starts an object-driven effect and returns its index or NONE on failure. While the object is shown,
   the first function controls scale_a and activity. An empty name means on with scale_a unchanged.
   The second supplies scale_b even if unnamed. A nonzero tint_color_index selects an object color. */
long __fastcall effect_new_as_object_attachment(
	long object_index, long tag_index, long scale_a_function, long scale_b_function, short tint_color_index);

/* Starts an effect on an object with the given marker name. The tag can use several markers
   of that name. The up and down markers start at the first match or at the object's first node
   if there is no match. They follow node_index, with NONE selecting node zero.
   Owner, tint and direction are optional. */
void __fastcall effect_start_at_named_marker(
	s_effect_owner const *owner, long object_index, long marker_name, real scale_a, long tag_index,
	short node_index, real scale_b, point3f const *tint_color, vector3f const *direction);

/* Starts an effect at the caller's world markers, which follow node_index (NONE selects node zero).
   With follows_functions, the effect ignores the supplied scales, tint and direction and uses two
   unnamed object functions. While shown, it stays active with scale_a zero and scale_b one unless scripted. */
void __fastcall effect_new_on_object_node(
	s_effect_owner const *owner, real scale_a, long tag_index, long object_index, short node_index,
	short marker_count, s_effect_marker *markers, real scale_b, point3f const *tint_color,
	vector3f const *direction, bool follows_functions);

/* Starts a world effect at the supplied markers. The owner is optional. A creation_mode of
   _effect_mode_force_creation allows deterministic effects. This call supplies no collision source,
   so neither mode tests range. */
void __fastcall effect_new_at_markers(
	s_effect_owner const *owner, long marker_count, s_effect_marker *markers, long creation_mode, long tag_index);

/* Returns true if a player's bounding sphere touches an effect's danger sphere, delaying a checkpoint.
   Tests all but first-person weapon markers under the first name. Skips stopped effects and zero
   radii. Hidden effects and those waiting for an event can count. */
bool __fastcall effects_any_near_player(void);

/* Queues lens flares, sprite beams and beams from the event's beam list for running, visible events.
   Also updates liquid opacity. */
void __fastcall effects_submit_visible_parts(void);

/* Updates attachments and visibility, releases finished effects and advances events by one game tick. */
void __fastcall effects_advance_tick(void);

/* Moves emitters that follow effects to their markers, then advances the root particle systems by dt seconds. */
void __fastcall effects_advance_frame(real dt);

/* Rebuilds attached effects' locations when a user equips the weapon. On removal, deletes only
   that user's first person weapon locations. */
void __fastcall effects_set_first_person_weapon(long user_index, long object_index, bool attach);

/* Sustains the effect for one update and returns true if it still exists. Returns false if it is gone.
   A sustained effect loops instead of finishing after its last event, and being hidden does not end it.
   Call this again before each update that should keep the effect sustained.
   Velocity, spawn half-width and half-height, and matrix are optional.
   The matrix replaces every marker transform with its scale reset to 1. */
bool __fastcall effect_sustain_with_motion(
	long effect_index, vector3f const *velocity, real scale_a, real scale_b, transform4x3f const *matrix,
	real const *spawn_extents);

/* Rebuilds marker locations after a model change for the first effect slot only. An empty effect slot
   ends the search even if later slots have effects. */
void __fastcall object_update_effect_locations(long object_index);

/* Returns true if it finds the first sound marker and writes its world position, direction and
   the effect's scale_a. Returns false if the marker list is empty. The caller must supply a live
   effect whose tag has a valid looping_sound_location index. */
bool __fastcall effect_get_looping_sound_position(
	long effect_index, point3f *point, vector3f *forward, real *scale);

/* Ends or detaches all effects that are on an object being deleted. */
void __stdcall effects_on_object_deleted(long object_index);

/* Restarts the effect and returns true if it still exists and has the given tag. */
bool __fastcall effect_restart_if_same_tag(long effect_index, long tag_index);

/* Queues visible running parts and updates liquid opacity while the game runs with the title screen
   or top menu in focus. Visits even hidden effects' particle systems at world locations only,
   ignoring cluster visibility and skipping camera volume tests. Distance fading still applies outside the sky. */
void __fastcall effects_submit_for_menu(void);

#endif
