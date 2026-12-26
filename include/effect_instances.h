/* An effect starts on an object, at given markers or at an impact and plays the events of its tag one
   after the other. */

#ifndef EFFECT_INSTANCES_H
#define EFFECT_INSTANCES_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_effect_marker;
struct s_effect_parameters;
struct s_effect_owner;
struct transform4x3f;

/* Allocates the pools of effects and effect locations, and those of the particle systems. */
void effects_pools_allocate(void);

/* Forgets the pools of the effects and of the particle systems. */
void effects_dispose(void);

/* Empties the effect and particle pools and marks them as usable for a new map. */
void effects_pools_make_valid(void);

void effects_dispose_from_old_map(void);

/* Deletes every effect and empties the pools of the particle systems. */
void __fastcall effects_delete_all(void);

/* Updates the clusters of effects and their particle systems. An attached effect takes its object's
   location and is deleted if the object is gone. An effect without an object needs a marker in a
   cluster. */
void effects_update_locations(void);

/* Fills in the markers of an effect at a hit (_marker_effect_normal to _marker_effect_up). */
enum { k_impact_marker_count = 6 };
void __fastcall effect_markers_from_impact(
	point3f const *point, vector3f const *direction, s_effect_marker *markers, vector3f const *normal);

/* Resets the data for a new effect, then sets its tag and markers. A mode of 1 sets forces_creation. */
void __fastcall effect_parameters_set_markers(
	s_effect_parameters *parameters, long tag_index, long marker_count, s_effect_marker *markers,
	long mode);

void __fastcall effect_pause_or_finish(long effect_index, bool finishes_on_resume);

/* Ends an effect. Without particle systems it is deleted; otherwise they stop emitting and the effect
   stays until they are gone. Returns true if nothing is left of it. */
bool __fastcall effect_finish(long effect_index);

/* Tells whether the effect's table of particle systems has a free entry. */
bool __fastcall effect_has_free_event_slot(long effect_index);

/* Enters a particle system in the first free entry of the effect's table. source_block is the address of its
   definition. */
void __fastcall effect_add_event_slot(long effect_index, long source_block, long particle_system_index);

/* Frees the entry of a particle system in the effect's table. */
void __fastcall effect_remove_event_slot(long effect_index, long particle_system_index);

/* Takes a particle system off an effect's list and out of its table. */
void __fastcall effect_remove_particle_system(long effect_index, long particle_system_index);

/* Tells whether the effect is on the unit of the player with the given user index. */
bool __fastcall effect_is_on_user_unit(long effect_index, long user_index);

/* Returns the new effect's index or NONE if creation fails or the first update deletes it. */
long __stdcall effect_new_from_parameters(s_effect_parameters *parameters);

/* Starts an effect on an object that follows the object's functions. The function names are those for the two
   scales, tint_color_index says which of the object's tint colors to use. */
long __fastcall effect_new_as_object_attachment(
	long object_index, long tag_index, long scale_a_function, long scale_b_function, short tint_color_index);

/* Starts an effect at a named object marker. The up and down markers use its world position and follow
   node_index, which defaults to node zero. */
void __fastcall effect_start_at_named_marker(
	s_effect_owner const *owner, long object_index, long marker_name, real scale_a, long tag_index,
	short node_index, real scale_b, point3f const *tint_color, vector3f const *direction);

/* Starts an effect attached to a node of an object, at markers that the caller supplies. With follows_functions it
   follows the object's functions. */
void __fastcall effect_new_on_object_node(
	s_effect_owner const *owner, real scale_a, long tag_index, long object_index, short node_index,
	short marker_count, s_effect_marker *markers, real scale_b, point3f const *tint_color,
	vector3f const *direction, bool follows_functions);

/* Starts an effect in the world at given markers for an owner. */
void __fastcall effect_new_at_markers(
	s_effect_owner const *owner, long marker_count, s_effect_marker *markers, long mode, long tag_index);

/* A checkpoint waits if a player's bounding sphere touches or overlaps a running effect's danger sphere.
   Only locations under the first marker name count, excluding first person weapon locations. */
bool __fastcall effects_any_near_player(void);

/* Queues the lens flares, light beams and beams of every effect whose event is running and visible. */
void __fastcall effects_submit_visible_parts(void);

/* Updates every effect for a game tick: its object, its visibility, its end and its events. */
void __fastcall effects_advance_tick(void);

/* Moves emitters that follow effects to their markers, then advances the root particle systems by a frame. */
void __fastcall effects_advance_frame(real dt);

/* Rebuilds attached effects' locations when a user equips the weapon. On removal, deletes only
   that user's first person weapon locations. */
void __fastcall effects_set_first_person_weapon(long user_index, long object_index, bool attach);

/* Keeps an effect going until its next update, with new velocity, scales and placement. values holds half
   the width and half the height of the area that particles start in. Returns false if the effect is
   gone. */
bool __fastcall effect_sustain_with_motion(
	long effect_index, vector3f const *velocity, real scale_a, real scale_b, transform4x3f const *matrix,
	real const *values);

/* Rebuilds marker locations after a model change for the first effect slot only. An empty slot ends the
   search even if later slots have effects. */
void __fastcall object_update_effect_locations(long object_index);

/* Returns the first sound location's world position and direction, along with the effect's scale_a.
   Returns false if the location is missing. */
bool __fastcall effect_get_looping_sound_position(
	long effect_index, point3f *point, vector3f *forward, real *scale);

/* Ends or detaches all effects that are on an object being deleted. */
void __stdcall effects_on_object_deleted(long object_index);

/* Starts an effect again if it still exists and is of the given tag; returns whether it did. */
bool __fastcall effect_restart_if_same_tag(long effect_index, long tag_index);

/* While a menu screen that shows effects has the focus, queues visible active effects and every effect's particle
   systems, even those of hidden effects. A focused screen without children counts only if it has no
   parent. */
void __fastcall effects_submit_for_menu(void);

extern bool g_effect_dead_biped_parts_enabled;

#endif
