/* Walls, portals and doors change how much sound reaches each listener. Playback settings route
   the sound to effects and supply the parameters sent to the sound processor. */

#ifndef SOUND_TRANSMISSION_AND_EFFECTS_H
#define SOUND_TRANSMISSION_AND_EFFECTS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "sound_driver_channels.h"

/* What the functions of an effect can follow. */
enum e_effect_input
{
	_effect_input_none,	/* always 0 */
	_effect_input_time,	/* whole seconds for a playing sound, elapsed seconds for a standalone track */
	_effect_input_scale,	/* source scale or the track's current scale */
	_effect_input_position_gain,	/* linear gain, multiplied by speaker gain for a per-speaker curve */
	k_effect_input_count
};

struct s_sound_transmission_view;
struct s_sound_effect_request;
struct s_sound_playback_effects;

// The driver reads these words and their byte count as unsigned in s_sound_channel_parameters.
// The buffer starts with a component count. Its size is measured in bytes.
struct s_sound_effect_buffer
{
	long data[k_sound_effect_word_count];
	long size;
};

/* A loop or effect track supplies these values to the curves that set processor parameters. */
struct s_effect_inputs
{
	real values[k_effect_input_count];
	vector3f direction; /* listener-relative position, zero for a standalone track */
};

/* NONE is unreachable. Ambient and non-world sounds reach any other listener. A world sound needs
   known clusters and either a shared leaf or cluster, or a cluster distance times scale below 256.
   Playback passes listener distance divided by maximum distance as scale. */
bool __fastcall sound_listener_is_unreachable(
	long listener_index, s_sound_transmission_view const *sound, real scale);

/* The name after the first entry's component block selects the voice buffer and mix bin.
   The sound tag supplies the default when the selected settings have no effect. */
void __fastcall sound_effect_set_request_routing(long tag_index, s_sound_effect_request *request);

/* The handle selects settings from the sound, globals or scenario. NONE selects the sound tag's
   defaults. The selected settings override the filter and each oscillator independently.
   If the first effect in either set has a definition tag and overrides, the selected playback
   must supply the effect used to build the blocks. Otherwise the effect size is zero. */
void __fastcall sound_playback_build_effects(
	long tag_index, long handle, s_effect_inputs const *inputs, s_sound_playback_effects *effects);

/* Build a standalone track's effect from its platform playback handle. The buffer stays untouched
   if the settings are missing or their first effect lacks a definition tag or overrides. */
void __fastcall sound_platform_build_effect_buffer(
	long handle, s_sound_effect_buffer *buffer, s_effect_inputs const *inputs);

enum { k_maximum_obstruction_tests = 72 };	/* per frame */

/* sound_listener_test_voice_obstruction writes the two hits and three attenuation values.
   sound_voice_update_position reads those values as a vector in the same order. */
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
		vector3f result;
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
CHECK_OFFSET(s_sound_voice_obstruction_test, cluster_index, 0x3c);

struct s_voice_position_batch
{
	long count;
	s_sound_voice_obstruction_test entries[k_maximum_obstruction_tests];
};

/* For this listener's entries outside the camera's leaf, add wall obstruction and measure portal
   attenuation and door occlusion between clusters. Each far cluster gets the greatest door occlusion
   among its doors. The batch stays unchanged without a camera in a known cluster. */
void __stdcall sound_listener_test_voice_obstruction(long listener_index, s_voice_position_batch *batch);

#endif
