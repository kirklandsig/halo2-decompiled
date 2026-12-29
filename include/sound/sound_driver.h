/* The sound driver streams recorded sounds through channels, places voices around the listener and
   mixes in the echoes of the two environments the listener can hear. Start with s_sound_driver_globals, which holds
   the channels, voices, listener and reverb settings. */

#ifndef SOUND_DRIVER_H
#define SOUND_DRIVER_H

#include "base_definitions.h"
#include <xtl.h>
#include "real_math_types.h"
#include "sound_stream_codecs.h"
#include "movie_player.h"
#include "sound_permutation_timing.h"
#include "sound_portal_angles.h"

enum
{
	k_sound_driver_channel_count = 0x80,	/* room for streams of all types together */
	k_sound_driver_voice_count = 0x40,	/* room for standard voices and extra effect voices together */
	k_sound_driver_no_voice = 0xff,	/* a stream without a voice buffer */
	k_sound_driver_standard_voice_count = 51,
	k_sound_driver_reverb_count = 2,
	k_sound_driver_impulse_count = 2,
	k_sound_effect_send_count = 3,	/* left, right and reverb */
	k_sound_driver_impulse_buffer_size = 1000, /* samples */
	k_sound_driver_mix_levels = 2, /* front and rear */
	k_sound_effect_settings_bytes = 0x30,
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
#define k_device_pitch_steps_per_cent 3.4133333f

/* The flags of a voice and of the parameters for its update. */
enum e_sound_driver_voice_flag
{
	_sound_driver_voice_submerged_flag = 0x1,	/* listener inside the cluster's fog zone at the last update */
	_sound_driver_voice_valid_flag = 0x2	/* the stored position and levels were sent to the device */
};

/* A buffer that places sounds around the listener. A standard voice uses a 3D buffer. Extra voices use a submix
   buffer, which plays whatever arrives on a mix bin (one of the device's 32 mixing buses), and may also have a
   3D buffer reading the same mix bin. Position is relative to the listener, in world units. Occlusion and
   obstruction run from 0 for no loss to 1 for full loss of high frequencies. */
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

/* The reverb of one environment, with the values that the device's I3DL2 reverb effect needs. room, room_hf,
   reflections and reverb are levels in decibels. Times are in seconds. diffusion and density are fractions of
   one. The driver keeps the last reverb for each environment. */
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
	real hf_reference; /* hertz */
	byte unknown38[0x48 - 0x38];
};

/* One of the two environments that the listener hears: its reverb, the arc from which it comes and its
   fade, a gain from 0 to 1 for the whole environment. */
struct s_sound_driver_environment
{
	s_sound_driver_reverb const *reverb;
	s_sound_portal_angles angles;
	real fade;
};

/* The three methods of c_sound_effects (sound_effect_sends.h) that the driver calls itself. The channels call
   the others through c_channel_effects_view. */
class c_sound_driver_effects
{
public:
	virtual void initialize(void *settings, void *buffers, bool rear) = 0;
	virtual void dispose() = 0;	/* empty in c_sound_effects */
	/* Sets the reverb, obstruction and occlusion (which the device calls I3DL2) and the filter of the sends. */
	virtual void set_i3dl2(void *parameters, long unused_surround) = 0;
};

/* The whole state of the driver. It groups channels by stream type (mono, stereo or WMA). A send routes a copy
   of a sound to a mix bin (sound_effect_sends.h). The effect sends, for left, right and reverb,
   read one s_sound_effect_settings starting at direct_effect_levels and one s_sound_effect_buffers starting
   at effect_mixbins. Each reverb feeds four speaker submixes. The movie player reads the prefix
   through direct_sound as s_bink_sound_settings to open the decoder without the driver types. */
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
	short last_channel[k_sound_channel_type_count]; /* inclusive */
	s_sound_driver_voice voices[k_sound_driver_voice_count];
	point3f listener_position;
	vector3f listener_forward;
	vector3f listener_up;
	byte unknown293c[0x2950 - 0x293c];
	s_sound_driver_reverb reverbs[k_sound_driver_reverb_count];
	real reverb_fades[k_sound_driver_reverb_count];
	s_sound_portal_angles reverb_angles[k_sound_driver_reverb_count];
	bool reverb_dirty[k_sound_driver_reverb_count]; /* sound_driver_end_frame must send the reverb */
	bool reverb_volumes_dirty[k_sound_driver_reverb_count]; /* the angles or the fade changed */
	dword direct_effect_levels[k_sound_driver_mix_levels]; /* decibels, as real bits */
	dword split_effect_levels[k_sound_driver_mix_levels]; /* in the same form */
	byte effect_settings[k_sound_effect_settings_bytes];
	long effect_mixbins[k_sound_effect_send_count];
	LPDIRECTSOUNDBUFFER plain_effect_buffers[k_sound_effect_send_count]; /* used for left and right */
	LPDIRECTSOUNDBUFFER spatial_effect_buffers[k_sound_effect_send_count]; /* 3D buffers, used for reverb */
	LPDIRECTSOUNDBUFFER submix_buffers[k_sound_driver_reverb_count * k_reverb_output_count];
	LPDIRECTSOUNDBUFFER impulse_buffers[k_sound_driver_impulse_count]; /* looping buffers that repeat a sound effect's curve */
	long impulse_ids[k_sound_driver_impulse_count]; /* last curve, initially NONE */
	DSCAPS caps;
	LPDIRECTSOUND direct_sound;
	c_sound_driver_effects *effects;
	byte unknown2ab8[4];
	real direct_gain; /* this gain and the next three are linear, from 0 to 1 */
	real direct_hf_gain;
	real reverb_gain;
	real unused_fourth_gain; /* from sound_driver_set_volumes, stored but never applied */
	long filter_cutoff; /* hertz */
	real filter_gain; /* decibels */
	dword last_reset_count; /* resets of the sound processor that sound_driver_begin_frame has handled */
};

/* The reverb and filter settings of the effect sends. The driver sends them at frame end if dirty is set.
   Direct and room levels are in hundredths of a decibel. */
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
	long filter_cutoff; /* hertz */
	real filter_gain; /* decibels */
};

extern s_sound_effect_parameters g_sound_driver_effect_parameters;

/* movie_player.h declares the pointer for the few fields that the movie player reads */
#define SOUND_DRIVER_GLOBALS ((s_sound_driver_globals *)g_sound_driver_globals)

#endif
