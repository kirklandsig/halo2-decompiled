/* Starting a sound at a fixed point, on an object or without a position. The play calls returning a long give the
   playing sound index, or NONE if playback fails. A scale of zero selects the lower gain, pitch and skip chance from
   the playback parameters, and one selects the upper values.
   sound_play_projectile_flyby plays a passing shot for one local listener. */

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
struct s_sound_permutation_choice;

/* A sound to play with the platform playback settings (filters, oscillators and effects) that a label names.
   On a node, a non-null variant chooses the pitch range and the recording (permutation) within it
   only if neither index is NONE.
   The choice still applies if the local player's view makes the node sound nonspatial.
   sound_play_position_with_label and sound_play_nonspatial_with_label ignore the variant.
   sound_play_at_marker_position uses only the tag and scale. */
struct s_sound_label_play
{
	long label;
	long tag_index;
	real scale;
	s_sound_permutation_choice const *variant;
};
CHECK_SIZE(s_sound_label_play, 0x10);

/* Fills in the marker that a sound on an object follows. The position and direction are relative
   to the selected node. NONE selects the first node.
   For a held weapon with _sound_definition_counts_voices_by_holder_flag, holder_index identifies
   the carrying unit. With the weapon callbacks, its weapons count as one source for the
   simultaneous voice limit on the same sound.
   Otherwise holder_index is NONE. The caller initializes description->flags. */
void __fastcall sound_marker_initialize(
	short node_index, point3f const *position, vector3f const *direction, long tag_index, long object_index,
	s_sound_source_description *description);

/* Starts the sound and any companion effect. A variant selects a pitch range and a recording
   (permutation) within that range. If either index is NONE, playback chooses both.
   Successful playback can extend the time other sounds stay quiet. Ignores tag NONE. */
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

/* Plays a sound without a place, with the platform playback settings of a label. Ignores play->variant. */
long __fastcall sound_play_nonspatial_with_label(s_sound_label_play const *play);

/* Starts a sound on an object. The update callback of source, which is required, gives the initial location.
   Returns NONE if it cannot. In first-person or following view, a world sound on the local unit or an object attached
   above or below it becomes nonspatial. spatialization is an e_sound_spatialization. platform_playback is a handle
   from sound_platform_playback_from_label, or NONE for the sound tag's own settings. variant chooses the recording
   if it supplies both indices. NULL or NONE in either index leaves both choices to playback. */
long __fastcall sound_play_from_object(
	long object_index, long tag_index, long spatialization, s_sound_marker const *marker,
	s_sound_source_callbacks const *source, real scale, long platform_playback,
	s_sound_permutation_choice const *variant);

/* Plays a sound at a world position or without a position. An active first-person or following view makes
   the sound nonspatial for the local player's unit and objects attached above or below it, unless the
   definition keeps it positioned. For nonspatial playback, if the globals name a sound mix, the position
   along the listener's left axis selects the stereo gains. */
long __fastcall sound_play_relative_to_camera(
	s_sound_position const *position, long object_index, long tag_index, real scale);

/* Plays a sound that follows a node of an object. Position and direction are relative to the node. NONE selects the
   first node. */
long __fastcall sound_play_on_node(
	long object_index, short node_index, point3f const *position, vector3f const *direction, real scale,
	long tag_index);

/* Plays a sound that follows a node of an object, as sound_play_on_node does, with the variant and the platform
   playback settings of play. */
long __fastcall sound_play_node_with_label(
	s_sound_label_play const *play, long object_index, short node_index, point3f const *position,
	vector3f const *direction);

/* Plays a sound that follows a node of the requested object. A named marker supplies the node index
   and the position and direction relative to that node. Even when a parent or holder supplies the
   marker, the sound follows the requested object. If the marker is missing, it follows the first node. */
long __fastcall sound_play_on_marker(long object_index, long marker_name, s_sound_label_play const *play);

/* Plays a sound where a marker is now, without following it. Goes through sound_play_relative_to_camera and uses only
   the tag and scale from play. */
long __fastcall sound_play_at_marker_position(
	long object_index, s_sound_label_play const *play, long marker_name);

/* Plays the sound of a projectile that flies past a local player's camera.
   Returns true if it requests the sound, even if playback fails.
   local_player_slot selects the camera. firing_player_datum_index includes the firing player's
   slot and the identifier that distinguishes successive players in it.
   displacement is the projectile's movement from origin along one segment of its path this tick.
   The nearest approach must lie on that segment, including its start but excluding its end,
   and strictly inside the audible radius.
   Skips inactive cameras and the shooter's own first-person or follow view.
   The sound plays at the square of the nearest distance from the camera, a fault of the original game.
   The offset from the camera to the nearest point keeps its length and is multiplied by the distance as well. */
bool __fastcall sound_play_projectile_flyby(
	long local_player_slot, long firing_player_datum_index, long tag_index, s_location const *location,
	point3f const *origin, vector3f const *displacement);

#endif
