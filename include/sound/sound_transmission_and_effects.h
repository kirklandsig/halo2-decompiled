/* What happens to a sound on its way to a listener: whether it can be heard at all, how much walls, portals and doors
   hold back, and which filter, oscillators and effect of its playback settings the sound processor applies.
   Clusters are regions of the level, and portals are the openings between them. A leaf is a small convex part of the
   level's space. */

#ifndef SOUND_TRANSMISSION_AND_EFFECTS_H
#define SOUND_TRANSMISSION_AND_EFFECTS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "sound_driver_channels.h"

/* The values that the curves of an effect can follow (values in s_effect_inputs). */
enum e_effect_input
{
	_effect_input_none,	/* always 0 */
	_effect_input_time,	/* whole seconds for a playing sound, elapsed seconds for a standalone track */
	_effect_input_scale,	/* source scale or the track's current scale */
	_effect_input_position_gain,	/* linear gain, multiplied by speaker gain for a per-speaker curve */
	k_effect_input_count
};

struct s_sound_transmission_view;
struct s_sound_play_state;
struct s_sound_playback_effects;

// The effect parameters of one sound for the sound processor: a count of components, then their blocks
// (s_effect_data_block). size is in bytes, and zero means no effect.
// The driver reads both the words and their byte count as unsigned in s_sound_channel_parameters.
struct s_sound_effect_buffer
{
	long data[k_sound_effect_word_count];
	long size;
};

/* The current values that an effect's curves turn into processor parameters. They come from a playing sound, either a
   one-shot or part of a loop (sound_voice_build_channel_properties), or from a standalone effect track
   (sound_effect_tracks.cpp). */
struct s_effect_inputs
{
	real values[k_effect_input_count];
	vector3f direction; /* listener-relative position, zero for a standalone track */
};

/* Tells whether a sound cannot reach a listener. The listener NONE is never reached. Ambient sounds and sounds without
   a place in the world reach every listener.
   Any other sound needs a known cluster at both ends and one of these: the listener's leaf, the listener's cluster, or
   a distance between the clusters that stays below k_sound_out_of_reach_distance when multiplied by scale.
   Playback passes the distance to the listener divided by the sound's maximum distance as scale. */
bool __fastcall sound_listener_is_unreachable(
	long listener_index, s_sound_transmission_view const *sound, real scale);

/* Requests the mix bin, and for the extra voice component also the voice buffer, that a sound's effect needs.
   A mix bin collects sound for one speaker or effect.
   The effect is the first one of the settings that the request selects, or of the sound tag's defaults if those have
   none. The name in the first entry of the effect's definition decides the bin.
   An effect without a definition or entry leaves the request as it was, and the defaults are not tried after it.
   A lookup that gives NONE leaves its own field as it was. */
void __fastcall sound_effect_set_request_routing(long tag_index, s_sound_play_state *request);

/* Collects the filter, the two oscillators and the effect parameters of a playing sound. An oscillator makes the pitch,
   or the loudness and filter, rise and fall.
   handle selects settings of the sound, the globals or the scenario, or no settings at all
   (sound_get_platform_playback). NONE selects the defaults of the sound tag.
   The defaults supply each filter or oscillator that the selected settings lack, also with the handle for no settings.
   A tag without defaults leaves such a pointer as the caller set it.
   The effect size is zero if neither first effect has both a definition tag and overrides. Otherwise the parameters
   always come from the first effect of the selected settings. It must then exist, with overrides and a definition that
   has an entry, even if only the default effect was complete. */
void __fastcall sound_playback_build_effects(
	long tag_index, long handle, s_effect_inputs const *inputs, s_sound_playback_effects *effects);

/* Builds the effect parameters of a standalone effect track, which belongs to no sound. The handle must therefore not
   select the settings of a sound.
   The buffer stays untouched unless the first effect of the settings has both a definition tag and overrides.
   That definition must have an entry. */
void __fastcall sound_platform_build_effect_buffer(
	long handle, s_sound_effect_buffer *buffer, s_effect_inputs const *inputs);

enum { k_maximum_obstruction_tests = 72 };	/* per frame */

/* What a sound loses on its way to a listener. Each value runs from 0 for no loss to 1 for a full one.
   sound_voice_update_position uses all three for a sound with a position. For one without, it uses only occlusion, to
   lower the sound's scale. */
struct s_sound_transmission_losses
{
	real obstruction;	/* by walls or distance */
	real portal_attenuation;	/* by the way from the sound to the listener's nearest portal. It lowers only the reverb. */
	real occlusion;	/* by doors */
};

/* One test of what lies between a listener and a playing sound. sound_voices_gather_obstruction_tests fills in the
   listener, the sound's place and the flags. It clears the losses and has_obstruction_hits. A test for doors alone
   sets both ignores_obstruction and skips_collision_traces. sound_listener_test_voice_obstruction updates the losses.
   result is the three losses as one record, which the voices read later.
   The forward hit is where a trace from the listener enters a wall, and the reverse hit where one from the sound does.
   Each fraction is the part of the way from its own end. The hits are set only together with has_obstruction_hits, and
   nothing reads them.
   Only skips_collision_traces turns the wall traces off. Nothing reads ignores_obstruction: sounds with a position that
   ignore obstruction get no test, so it is false for each with a position and true for each without. */
struct s_sound_voice_obstruction_test
{
	long listener_index;
	point3f forward_hit_point;
	point3f reverse_hit_point;
	real forward_hit_fraction;
	real reverse_hit_fraction;
	point3f position;
	union
	{
		s_sound_transmission_losses result;
		struct
		{
			real obstruction;
			real portal_attenuation;
			real occlusion;
		};
	};
	long cluster_index;
	long leaf_index;
	bool is_non_spatial;
	bool has_obstruction_hits;
	bool ignores_obstruction;
	bool skips_collision_traces;
};
CHECK_SIZE(s_sound_voice_obstruction_test, 0x48);
CHECK_OFFSET(s_sound_voice_obstruction_test, result, 0x30);
CHECK_OFFSET(s_sound_voice_obstruction_test, obstruction, 0x30);
CHECK_OFFSET(s_sound_voice_obstruction_test, occlusion, 0x38);
CHECK_OFFSET(s_sound_voice_obstruction_test, cluster_index, 0x3c);

/* All the tests of one frame, for every listener. */
struct s_voice_position_batch
{
	long count;
	s_sound_voice_obstruction_test entries[k_maximum_obstruction_tests];
};

/* Measures what walls, portals and doors hold back from each sound that one listener hears, and stores it in the
   batch's tests for that listener. listener_index is a valid local player index. Nothing changes without a camera in a
   known cluster, or for a sound in the camera's own leaf.
   Obstruction comes from wall traces. A positioned sound that skips them uses both the direct distance to the listener
   and the distance between the clusters if they differ. It then needs a known cluster.
   The other two losses need two different known clusters. Occlusion is the strongest obstruction of a door that has
   these clusters on opposite sides. A sound without a position gets no other loss.
   Portal attenuation is only for a positioned sound, and only if its cluster and the listener's differ in
   environment_path_index, the list of portals that lead to clusters with another sound environment. It grows with the
   distance from the sound to the portal nearest the listener.
   If the listener's cluster has no portal, a positioned sound gets no occlusion. Its portal attenuation is full
   when the environment path indices differ and zero when they match. */
void __stdcall sound_listener_test_voice_obstruction(long listener_index, s_voice_position_batch *batch);

#endif
