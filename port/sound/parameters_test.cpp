/* Feed deterministic authoring values through the game's channel parameter writer. */
#include "../../src/sound_driver_channels.cpp"

s_bink_sound_settings *g_sound_driver_globals;
static s_sound_driver_globals driver;

void program_oscillators(LPDIRECTSOUNDSTREAM stream, bool pitch, bool combined, bool extremes)
{
    g_sound_driver_globals = (s_bink_sound_settings *)&driver;
    driver.channels[0].stream = stream;
    s_sound_lfo_parameters vibrato = {}, tremolo = {};
    s_sound_channel_parameters parameters = {};
    s_sound_filter_parameters filter = {};
    if (pitch) {
        vibrato.values[0].lower = extremes ? 60.f : .002f;
        vibrato.values[1].lower = extremes ? 30.f : 11.71875f;
        vibrato.values[2].lower = extremes ? -2.f : .5f;
        parameters.pitch_lfo = &vibrato;
    }
    if (combined) {
        tremolo.values[1].lower = extremes ? 100.f : 11.71875f;
        tremolo.values[2].lower = extremes ? -20.f : 1.5f;
        tremolo.values[3].lower = extremes ? 10.f : -3.f;
        parameters.combined_lfo = &tremolo;
        filter.mode = 1;
        filter.coefficients[0].lower = 1200;
        parameters.filter = &filter;
    }
    sound_driver_apply_channel_effects(0, &parameters, true);
}

void program_envelope(LPDIRECTSOUNDSTREAM stream, real attack, real release)
{
    s_sound_stream channel = {};
    channel.stream = stream;
    sound_stream_set_envelope(&channel, attack, release);
}

void sound_driver_voice_environment_set(long index, s_decibels attenuation);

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
