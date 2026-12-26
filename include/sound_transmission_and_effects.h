/* How the level and effects change a sound: whether it reaches a listener at all, how much walls, portals
   and doors between them hold it back, and the parameter blocks that its sound effects send to the
   sound processor. */

#ifndef SOUND_TRANSMISSION_AND_EFFECTS_H
#define SOUND_TRANSMISSION_AND_EFFECTS_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_sound_transmission_view;
struct s_sound_effect_request;
struct s_sound_playback_effects;
struct s_sound_effect_buffer;
struct s_voice_position_batch;

/* What the functions of an effect can follow. */
enum e_effect_input
{
	_effect_input_none,	/* always 0 */
	_effect_input_time,	/* the seconds that the sound has played */
	_effect_input_scale,
	_effect_input_position_gain,
	k_effect_input_count
};

/* The inputs of the functions of an effect, and the direction of the sound. */
struct s_effect_inputs
{
	real values[k_effect_input_count];
	vector3f direction;
};

/* A missing listener is unreachable. */
bool __fastcall sound_listener_is_unreachable(
	long listener_index, s_sound_transmission_view const *sound, real scale);

/* Sets the voice effect and the mix bin of a sound that is about to start, from the first component of its
   effect. The effect of its own playback settings goes before that of its class. */
void __fastcall sound_effect_set_request_routing(long tag_index, s_sound_effect_request *request);

/* The sound can override the class filter, pitch oscillator and filter oscillator separately. A valid
   effect on either the class or the sound triggers construction of the sound's effect blocks. */
void __fastcall sound_playback_build_effects(
	long tag_index, long handle, s_effect_inputs const *inputs, s_sound_playback_effects *effects);

/* Writes the effect data of playback settings that belong to no sound. Without an effect the buffer is
   left as it is. */
void __fastcall sound_platform_build_effect_buffer(
	long handle, s_sound_effect_buffer *buffer, s_effect_inputs const *inputs);

/* Tests the sounds of one listener. First each cluster on the far side of a door that matters to the
   camera's cluster gets the highest gain of all such doors, from sound_portal_get_obstruction. */
void __stdcall sound_listener_test_voice_obstruction(long listener_index, s_voice_position_batch *batch);

#endif
