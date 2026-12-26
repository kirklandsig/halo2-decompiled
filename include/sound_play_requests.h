/* Starts sounds: at a place in the world, on a node or marker of an object, or without a place. */

#ifndef SOUND_PLAY_REQUESTS_H
#define SOUND_PLAY_REQUESTS_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_sound_source_description;
struct s_sound_request;
struct s_sound_position;
struct s_sound_label_play;
struct s_sound_marker;
struct s_sound_source_callbacks;
struct s_location;

/* Sets the marker's node (NONE selects the first), node-relative position and direction. Only a weapon
   with a linked sound and a holder supplies a holder_index. Otherwise it is NONE. */
void __fastcall sound_marker_initialize(
	short node_index, point3f const *position, vector3f const *direction, long tag_index, long object_index,
	s_sound_source_description *description);

/* Starts a sound and returns its index or NONE. */
long __fastcall sound_play_request(s_sound_request const *request, long tag_index);

/* Plays a sound at a fixed place in the world. */
long __fastcall sound_play_at_position(s_sound_position const *position, real scale, long tag_index);

/* Plays a sound at a fixed place in the world with the platform playback settings of a label. Ignores
   variant. */
long __fastcall sound_play_position_with_label(
	s_sound_position const *position, s_sound_label_play const *play);

/* Plays a sound that has no place in the world. */
long __fastcall sound_play_nonspatial(real scale, long tag_index);

/* Plays a sound of the game event queue. When it stops, game_event_sound_on_stop lets the next one start. */
long __fastcall sound_play_queued_event(real scale, long tag_index);

/* Plays a sound without a place, with the platform playback settings of a label. Ignores variant. */
long __fastcall sound_play_nonspatial_with_label(s_sound_label_play const *play);

/* The source must supply an initial location or the request returns NONE. */
long __fastcall sound_play_from_object(
	long object_index, long tag_index, long spatialization, s_sound_marker const *marker,
	s_sound_source_callbacks const *source, real scale, long platform_playback, char const *variant);

/* For a local player's object in an active first-person or following view, uses nonspatial sound unless
   flag 0x4 forces world positioning. */
long __fastcall sound_play_relative_to_camera(
	s_sound_position const *position, long object_index, long tag_index, real scale);

/* Plays a sound that follows a node of an object. value is the node, where NONE means the first, and
   position and direction are relative to it. */
long __fastcall sound_play_on_node(
	long object_index, short node_index, point3f const *position, vector3f const *direction, real scale,
	long tag_index);

/* The same as sound_play_on_node, with the variant and the platform playback settings of play. */
long __fastcall sound_play_node_with_label(
	s_sound_label_play const *play, long object_index, short node_index, point3f const *position,
	vector3f const *direction);

/* Plays a sound that follows a marker of an object, or the object's first node if it has no such marker. */
long __fastcall sound_play_on_marker(long object_index, long marker_name, s_sound_label_play const *play);

/* Plays a sound where a marker of an object is now; it does not follow the marker. Of play only the sound
   and the scale are used. */
long __fastcall sound_play_at_marker_position(
	long object_index, s_sound_label_play const *play, long marker_name);

/* Requests a flyby when the closest approach to an active camera falls within the audible radius and on
   this tick's path, including its start but excluding its end. */
bool __fastcall sound_play_projectile_flyby(
	long local_player_index, long firing_player_index, long tag_index, s_location const *location,
	point3f const *origin, vector3f const *direction);

#endif
