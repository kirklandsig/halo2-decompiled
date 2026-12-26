/* Walls, portals and doors change how much sound reaches each listener. Playback settings route
   the sound to effects and supply the parameters sent to the sound processor. */

#ifndef SOUND_TRANSMISSION_AND_EFFECTS_H
#define SOUND_TRANSMISSION_AND_EFFECTS_H

#include "base_definitions.h"
#include "real_math_types.h"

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
struct s_sound_effect_buffer;
struct s_voice_position_batch;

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

/* Use the first component of the selected effect, falling back to the sound tag's default when
   the selected settings have no effect. Set only the voice buffer and mix bin the component supplies. */
void __fastcall sound_effect_set_request_routing(long tag_index, s_sound_effect_request *request);

/* Start with the sound tag's defaults. handle selects platform playback settings, or NONE for
   the defaults. Selected settings override the filter and each oscillator independently.
   If either first effect has a definition tag and at least one override, the selected playback
   must supply the effect used to build the blocks. Otherwise set the effect size to zero. */
void __fastcall sound_playback_build_effects(
	long tag_index, long handle, s_effect_inputs const *inputs, s_sound_playback_effects *effects);

/* Build a standalone track's effect from its platform playback handle. The buffer stays untouched
   if the settings are missing or their first effect lacks a definition tag or overrides. */
void __fastcall sound_platform_build_effect_buffer(
	long handle, s_sound_effect_buffer *buffer, s_effect_inputs const *inputs);

/* For this listener's entries outside the camera's leaf, add wall obstruction and measure portal
   attenuation and door occlusion between clusters. Each far cluster gets the greatest door occlusion
   among its doors. The batch stays unchanged without a camera in a known cluster. */
void __stdcall sound_listener_test_voice_obstruction(long listener_index, s_voice_position_batch *batch);

#endif
