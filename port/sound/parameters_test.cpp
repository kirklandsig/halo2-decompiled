/* Calls the game's own functions that set a channel's oscillators, filter and
   envelope and a voice's room effects, for processing_test.cpp. Fixed numbers
   take the place of a sound's own. This file includes
   src/sound/sound_driver_channels.cpp, which alone declares the oscillators' records,
   and takes that file's place in the program. The functions for the envelope
   and the room effects are in other files of the game. */
#include "../../src/sound/sound_driver_channels.cpp"

s_bink_sound_settings *g_sound_driver_globals;
static s_sound_driver_globals driver;

/* Sets the pitch oscillator, the oscillator that controls filter cutoff
   and volume, or both. If pitch and combined are both false, the driver
   turns both oscillators off. With combined set, the channel also gets a
   low-pass filter at 1,200 Hz. Otherwise its filter is turned off.
   The usual settings give a pitch delay of 3 steps, a rate of 512 units
   per step and depths of 64, 24 and -48. The extreme settings exceed
   the device's limits. */
void program_oscillators(LPDIRECTSOUNDSTREAM stream, bool pitch, bool combined, bool extremes)
{
    g_sound_driver_globals = (s_bink_sound_settings *)&driver;
    driver.channels[0].stream = stream;
    s_sound_lfo_parameters vibrato = {}, tremolo = {};
    s_sound_channel_parameters parameters = {};
    s_sound_filter_parameters filter = {};
    if (pitch) {
        vibrato.values[_lfo_delay].lower = extremes ? 60.f : .002f;
        vibrato.values[_lfo_frequency].lower = extremes ? 30.f : 11.71875f;
        vibrato.values[_lfo_pitch_depth].lower = extremes ? -2.f : .5f;
        parameters.pitch_lfo = &vibrato;
    }
    if (combined) {
        tremolo.values[_lfo_frequency].lower = extremes ? 100.f : 11.71875f;
        tremolo.values[_lfo_filter_cutoff].lower = extremes ? -20.f : 1.5f;
        tremolo.values[_lfo_amplitude].lower = extremes ? 10.f : -3.f;
        parameters.combined_lfo = &tremolo;
        filter.mode = _sound_filter_low_pass;
        filter.frequencies_and_gains[0].lower = 1200;
        parameters.filter = &filter;
    }
    sound_driver_apply_channel_effects(0, &parameters, true);
}

void program_envelope(LPDIRECTSOUNDSTREAM stream, real attack_seconds, real release_seconds)
{
    s_sound_stream channel = {};
    channel.stream = stream;
    sound_stream_set_envelope(&channel, attack_seconds, release_seconds);
}

void sound_driver_voice_environment_set(long index, s_decibels attenuation);

/* Sets the voice's room effects with 50% occlusion, 75% obstruction
   and an attenuation of -6 dB. */
void program_voice_room(LPDIRECTSOUNDBUFFER buffer)
{
    g_sound_driver_globals = (s_bink_sound_settings *)&driver;
    driver.voices[0].buffer = buffer;
    driver.direct_gain = .5f;
    driver.direct_hf_gain = .75f;
    driver.reverb_gain = .25f;
    driver.voices[0].occlusion = .5f;
    driver.voices[0].obstruction = .75f;
    g_sound_driver_effect_parameters.filter_cutoff = 2400;
    g_sound_driver_effect_parameters.filter_gain = 6;
    sound_driver_voice_environment_set(0, s_decibels(-6.f));
}
