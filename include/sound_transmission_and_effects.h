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

/* Returns true if the sound cannot reach the listener. NONE is unreachable. Ambient and non-world sounds
   reach any other listener. A leaf is a small convex part of the level's space. Clusters are regions
   connected by openings called portals.
   A non-ambient world sound needs known clusters and either a shared leaf or cluster, or a cluster
   distance times scale below k_sound_out_of_reach_distance.
   Playback passes listener distance divided by maximum distance as scale. */
bool __fastcall sound_listener_is_unreachable(
	long listener_index, s_sound_transmission_view const *sound, real scale);

/* Chooses the driver's voice buffer and mix bin for a sound that is about to start.
   A mix bin collects sound for a speaker or for further processing. The name in the first entry of the
   effect tag determines the routing. The sound tag supplies the default when the selected settings have
   no effect. */
void __fastcall sound_effect_set_request_routing(long tag_index, s_sound_effect_request *request);

/* Collects the filter, the oscillators and the effect parameters that the driver applies to a sound.
   The handle selects platform playback settings from the sound, globals or scenario. NONE selects the sound tag's
   defaults. The selected settings override the filter and each oscillator independently.
   If the first effect in either set has a definition tag and overrides, the selected playback must supply the effect
   used to build the blocks. Otherwise the effect size is zero. */
void __fastcall sound_playback_build_effects(
	long tag_index, long handle, s_effect_inputs const *inputs, s_sound_playback_effects *effects);

/* Builds the effect parameters of a standalone track from its platform playback handle.
   The handle must not select settings from a sound tag. A standalone track has no sound tag to look up.
   The buffer stays untouched if the settings are missing or their first effect lacks a definition tag
   or overrides. */
void __fastcall sound_platform_build_effect_buffer(
	long handle, s_sound_effect_buffer *buffer, s_effect_inputs const *inputs);

enum { k_maximum_obstruction_tests = 72 };	/* per frame */

/* Records what lies between one listener and one sound. The caller supplies the listener, the sound's place
   and the test flags. For a positioned sound, ignores_obstruction records the source setting.
   A channel that needs only the loss between clusters sets both ignores_obstruction and skips_collision_traces.
   The test uses skips_collision_traces to decide whether to trace through walls.
   A fresh test starts with has_obstruction_hits and all three components of result clear.
   sound_listener_test_voice_obstruction leaves entries in the listener's leaf unchanged.
   In another leaf it can add to obstruction even within the same cluster. It sets portal attenuation
   and occlusion only between different known clusters.
   The hit points and fractions, one from each end of the path, are valid only if has_obstruction_hits is set.
   sound_voice_update_position reads obstruction, portal attenuation and occlusion as the three components
   of the vector result. */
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

/* The tests of a frame, for all listeners. */
struct s_voice_position_batch
{
	long count;
	s_sound_voice_obstruction_test entries[k_maximum_obstruction_tests];
};

/* Tests the paths from a listener to its sounds in the batch. Outside the camera's leaf, it adds
   obstruction from wall traces. A spatial sound that skips traces can get obstruction from the
   distance between clusters instead.
   It measures portal attenuation and door occlusion between different known clusters.
   For each cluster on the far side of a door, it keeps the greatest occlusion among the doors that
   affect this listener. A spatial sound gets zero door occlusion if the listener's cluster has no portal.
   A non-spatial sound uses the cluster's door occlusion directly.
   The batch stays unchanged without a camera in a known cluster. */
void __stdcall sound_listener_test_voice_obstruction(long listener_index, s_voice_position_batch *batch);

#endif
