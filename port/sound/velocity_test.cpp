/* The game's own Doppler shift and its own writer of a channel's pitch, for
   processing_test.cpp: they give a stream of the device its pitch. */
#include "../../src/sound_playback.cpp"
/* The pitch writer's view of a channel's record gets a name of its own. */
#define s_sound_channel s_sound_updated_channel
#include "../../src/sound_driver_channel_properties.cpp"
#undef s_sound_channel

s_sound_system_clock_view *g_sound_system_globals;

/* The game's writer gives a running channel its pitch: one of the three sample rates, and cents. */
void program_pitch(LPDIRECTSOUNDSTREAM stream, long format, real cents)
{
    static s_sound_driver_globals driver;
    s_bink_sound_settings *saved_driver = g_sound_driver_globals;
    g_sound_driver_globals = (s_bink_sound_settings *)&driver;
    driver.is_initialized = true;
    driver.channels[0].stream = stream;
    driver.channels[0].is_initialized = 1;
    driver.channels[0].pitch = 32767;
    s_looping_channel_properties input;
    memset(&input, 0, sizeof(input)); /* its levels' own constructor sets nothing */
    input.buffer_index = NONE;
    input.sample_rate_index = format;
    input.pitch = cents;
    sound_driver_channel_update(0, &input, NULL, false);
    g_sound_driver_globals = saved_driver;
}

/* The pitch of a source 10 units in front of the listener, both moving along
   the line between them. SCALE multiplies the shift. */
void program_velocity(LPDIRECTSOUNDSTREAM stream, real source_speed, real listener_speed, real scale)
{
    s_sound_system_view system = {};
    s_sound_listener &ear = system.listeners[0];
    ear.transform_scale = 1;
    ear.forward.i = ear.left.j = ear.up.k = 1;
    ear.velocity.i = listener_speed;
    s_sound_position point = {};
    point.position.x = 10;
    point.velocity.i = source_speed;
    s_sound_system_clock_view *saved = g_sound_system_globals;
    g_sound_system_globals = (s_sound_system_clock_view *)&system;
    real cents = sound_listener_get_doppler_pitch(0, &point);
    g_sound_system_globals = saved;

    /* A running channel with current routing only needs its new pitch. */
    program_pitch(stream, 1, scale * cents);
}
