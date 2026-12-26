/* The sound driver, the layer between the game's sounds and the sound device: its state, with the channels
   that stream sounds, the voices that place them in the world, and the reverbs around the listener. The
   driver's functions are in sound_driver_initialization.cpp, sound_driver_channels.cpp,
   sound_driver_channel_properties.cpp and sound_driver_voices_and_fades.cpp. */

#ifndef SOUND_DRIVER_H
#define SOUND_DRIVER_H

#include "base_definitions.h"
#include <xtl.h>
#include "real_math_types.h"
#include "sound_stream_codecs.h"
#include "movie_player.h"
#include "sound_permutation_timing.h"

enum
{
	k_sound_driver_channel_count = 0x80,
	k_sound_driver_voice_count = 0x40,
	k_sound_driver_no_voice = 0xff,	/* a stream without a voice buffer */
	k_sound_driver_standard_voice_count = 51,
	k_sound_driver_reverb_count = 2,
	k_sound_driver_impulse_count = 2,
	k_sound_effect_send_count = 3,	/* left, right and reverb */
	k_sound_driver_impulse_buffer_size = 1000,
	k_reverb_output_count = 4	/* the speakers that each reverb plays to */
};

// Each pair of direct or split levels sets the front and rear speakers separately.
enum
{
	_front_level = 0,
	_rear_level = 1
};

#define k_channel_envelope_seconds 0.1f

/* The pitch of the sound device has 4096 steps to an octave, and 0 is 48000 samples a second. The other sample
   rates lie this much below it. */
enum
{
	k_device_pitch_steps_per_octave = 4096,
	k_sound_22050_pitch = 0x11f5,
	k_sound_44100_pitch = 0x1f5,
	k_sound_32000_pitch = 0x95c
};
#define k_device_pitch_steps_per_cent 3.41333334f

/* The flags of a voice and of the parameters for its update. */
enum e_sound_driver_voice_flag
{
	_sound_driver_voice_submerged_flag = 0x1,	/* the listener is under water; in a voice, at the last update */
	_sound_driver_voice_valid_flag = 0x2	/* the stored position and levels were sent to the device */
};

/* A standard voice uses a 3D buffer to place a sound in the world. Extra voices use a submix buffer
   and may also have a 3D buffer reading the same mix bin. */
struct s_sound_driver_voice
{
	dword input_mixbin;
	byte flags;	/* e_sound_driver_voice_flag */
	byte unknown05[3];
	point3f position;
	byte unknown14[0x2c - 0x14];
	real occlusion;
	real obstruction;
	LPDIRECTSOUNDBUFFER buffer;
	LPDIRECTSOUNDBUFFER submix;
};

/* the reverb of an environment; its levels are in decibels, its times in seconds */
struct s_sound_driver_reverb
{
	byte unknown00[8];
	real room;
	real room_hf;
	real room_rolloff;
	real decay_time;
	real decay_hf_ratio;
	real reflections;
	real reflections_delay;
	real reverb;
	real reverb_delay;
	real diffusion;
	real density;
	real hf_reference;
	byte unknown38[0x48 - 0x38];
};

/* The directions from which the reverb of an environment comes: a range of angles in radians. From how
   much of a speaker's half of the circle the range covers, sound_driver_end_frame works out the speaker's
   volume, changed by scale and offset. */
struct s_sound_driver_occlusion
{
	real minimum;
	real maximum;
	real scale;
	real offset;
};

/* the sends to the effects, as the driver sees them (g_sound_driver_effects, whose class c_sound_effects
   is in sound_stream_codecs.cpp) */
class c_sound_driver_effects
{
public:
	virtual void initialize(void *settings, void *buffers, bool rear) = 0;
	virtual void dispose() = 0;
	virtual void set_i3dl2(void *parameters, long unused) = 0;
};

/* The state of the driver. The channels stand in three groups by the type of their stream (first_channel and
   last_channel): mono, stereo and WMA. effect_levels_a, effect_levels_b and effect_settings together are the
   settings of the effect sends (s_sound_effect_settings in sound_stream_codecs.cpp), and effect_mixbins,
   effect_buffers_a and effect_buffers_b are their buffers (s_sound_effect_buffers there). submix_buffers are
   the four speakers of each reverb. */
struct s_sound_driver_globals
{
	bool is_initialized;
	bool surround;
	byte unknown0002[2];
	short channel_count;
	short voice_count;
	short standard_voice_count;
	byte unknown000a[2];
	s_sound_stream channels[k_sound_driver_channel_count];
	short first_channel[k_sound_channel_type_count];
	short last_channel[k_sound_channel_type_count];
	s_sound_driver_voice voices[k_sound_driver_voice_count];
	point3f listener_position;
	vector3f listener_forward;
	vector3f listener_up;
	byte unknown293c[0x2950 - 0x293c];
	s_sound_driver_reverb reverbs[k_sound_driver_reverb_count];
	real reverb_scales[k_sound_driver_reverb_count];
	s_sound_driver_occlusion occlusions[k_sound_driver_reverb_count];
	bool reverb_dirty[k_sound_driver_reverb_count];
	bool occlusion_dirty[k_sound_driver_reverb_count];
	dword effect_levels_a[2];
	dword effect_levels_b[2];
	byte effect_settings[0x30];
	long effect_mixbins[k_sound_effect_send_count];
	LPDIRECTSOUNDBUFFER effect_buffers_a[k_sound_effect_send_count];
	LPDIRECTSOUNDBUFFER effect_buffers_b[k_sound_effect_send_count];
	LPDIRECTSOUNDBUFFER submix_buffers[k_sound_driver_reverb_count * k_reverb_output_count];
	LPDIRECTSOUNDBUFFER impulse_buffers[k_sound_driver_impulse_count];
	long impulse_ids[k_sound_driver_impulse_count];
	DSCAPS caps;
	LPDIRECTSOUND direct_sound;
	c_sound_driver_effects *effects;
	byte unknown2ab8[4];
	real direct_gain;
	real direct_hf_gain;
	real reverb_gain;
	real volume_d;
	long filter_cutoff;
	real filter_gain;
	dword last_reset_count;
};

/* the parameters of the effect sends; when dirty is set, they are sent at the end of the frame */
struct s_sound_effect_parameters
{
	bool dirty;
	byte unknown01[3];
	long direct;
	long direct_hf;
	long room;
	long room_hf;
	real room_rolloff;
	long obstruction_hf_level;
	real obstruction_lf_ratio;
	long occlusion_hf_level;
	real occlusion_lf_ratio;
	long filter_cutoff;
	real filter_gain;
};

extern s_sound_effect_parameters g_sound_driver_effect_parameters;

struct s_bink_sound_settings;

/* movie_player.h declares the pointer for the few fields that the movie player reads */
#define SOUND_DRIVER_GLOBALS ((s_sound_driver_globals *)g_sound_driver_globals)

#endif
