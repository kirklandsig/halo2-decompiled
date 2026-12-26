/* Sounds can stay at one point, follow an object or play without a position. The play calls returning
   a long give the playing sound index, or NONE if playback fails. A scale of zero selects the lower
   gain, pitch and skip chance from the playback parameters, and one selects the upper values. */

#ifndef SOUND_PLAY_REQUESTS_H
#define SOUND_PLAY_REQUESTS_H

#include "base_definitions.h"
#include "layout_checks.h"

union point3f;
union vector3f;
struct s_sound_source_description;
struct s_sound_request;
struct s_sound_position;
struct s_sound_marker;
struct s_sound_source_callbacks;
struct s_location;

/* The label names platform playback settings. On a node, a non-null variant points to the two bytes
   of s_sound_permutation_choice, pitch range first. Fixed-position and nonspatial playback ignore it.
   sound_play_at_marker_position uses only the tag and scale. */
struct s_sound_label_play
{
	long label;
	long tag_index;
	real scale;
	char const *variant;
};
CHECK_SIZE(s_sound_label_play, 0x10);

/* Sets the marker's node (NONE selects the first), node-relative position and direction. Only a weapon
   with a linked sound and a holder supplies a holder_index. Otherwise it is NONE.
   The caller initializes description->flags. */
void __fastcall sound_marker_initialize(
	short node_index, point3f const *position, vector3f const *direction, long tag_index, long object_index,
	s_sound_source_description *description);

/* Start the sound and any companion effect. A variant selects a recording only if it supplies
   both indices. Successful playback can extend the time other sounds stay quiet. Ignore tag NONE. */
long __fastcall sound_play_request(s_sound_request const *request, long tag_index);

/* Plays a sound at a fixed place in the world. */
long __fastcall sound_play_at_position(s_sound_position const *position, real scale, long tag_index);

/* Play at a fixed world position using the label's platform playback settings. Ignore play->variant. */
long __fastcall sound_play_position_with_label(
	s_sound_position const *position, s_sound_label_play const *play);

/* Plays a sound that has no place in the world. */
long __fastcall sound_play_nonspatial(real scale, long tag_index);

/* Plays a sound of the game event queue. When it stops, game_event_sound_on_stop lets the next one start. */
long __fastcall sound_play_queued_event(real scale, long tag_index);

/* Plays a sound without a place, with the platform playback settings of a label. Ignores variant. */
long __fastcall sound_play_nonspatial_with_label(s_sound_label_play const *play);

/* In first-person or following view, a world sound on the local unit or an object attached above
   or below it becomes nonspatial. source must supply an update callback. Return NONE if it cannot
   give an initial location. variant is NULL or points to an s_sound_permutation_choice. */
long __fastcall sound_play_from_object(
	long object_index, long tag_index, long spatialization, s_sound_marker const *marker,
	s_sound_source_callbacks const *source, real scale, long platform_playback, char const *variant);

/* For a local player's object in an active first-person or following view, uses nonspatial sound unless
   the definition keeps it in the world. The listener's left axis selects the stereo gains. */
long __fastcall sound_play_relative_to_camera(
	s_sound_position const *position, long object_index, long tag_index, real scale);

/* Position and direction follow the selected node. NONE selects the first node. */
long __fastcall sound_play_on_node(
	long object_index, short node_index, point3f const *position, vector3f const *direction, real scale,
	long tag_index);

/* The same as sound_play_on_node, with the variant and the platform playback settings of play. */
long __fastcall sound_play_node_with_label(
	s_sound_label_play const *play, long object_index, short node_index, point3f const *position,
	vector3f const *direction);

/* Plays a sound that follows a marker of an object, or the object's first node if it has no such marker. */
long __fastcall sound_play_on_marker(long object_index, long marker_name, s_sound_label_play const *play);

/* Sample the marker once and play relative to the camera using only the tag and scale from play. */
long __fastcall sound_play_at_marker_position(
	long object_index, s_sound_label_play const *play, long marker_name);

/* Return true if a flyby was requested, even if it failed to play. direction is the displacement
   this tick. The nearest approach must lie on that segment (end excluded) and strictly inside the
   audible radius. Skip inactive cameras and the shooter's own first-person or follow view.
   The unnormalized offset places the sound at the square of the nearest distance from the camera. */
bool __fastcall sound_play_projectile_flyby(
	long local_player_index, long firing_player_index, long tag_index, s_location const *location,
	point3f const *origin, vector3f const *direction);

#endif
