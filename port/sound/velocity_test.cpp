/* Drive the game's radial velocity calculation and channel pitch writer together. */
#include "../../src/unknown_124f90.cpp"
#include "../../src/unknown_21fa80.cpp"

s_4e6380 *g_4e6380;

void program_velocity(LPDIRECTSOUNDSTREAM stream, real source_speed, real listener_speed, real scale)
{
    s_sound_system_view system = {};
    s_sound_listener &ear = system.listeners[0];
    ear.velocity_scale = 1;
    ear.forward.i = ear.left.j = ear.up.k = 1;
    ear.velocity.i = listener_speed;
    s_sound_position point = {};
    point.position.x = 10;
    point.velocity.i = source_speed;
    s_4e6380 *saved = g_4e6380;
    g_4e6380 = (s_4e6380 *)&system;
    real cents = function_12a9d0(0, &point);
    g_4e6380 = saved;

    /* A running channel with current routing only needs its new pitch. */
    static s_sound_driver_globals driver;
    s_bink_sound_settings *saved_driver = g_51ebe4;
    g_51ebe4 = (s_bink_sound_settings *)&driver;
    driver.unknown0000 = true;
    driver.channels[0].stream = stream;
    driver.channels[0].unknown03_0 = 1;
    driver.channels[0].unknown08 = 32767;
    s_channel_update_input input = {};
    input.voice_index = NONE;
    input.format = 1;
    input.pitch = scale * cents;
    function_21fa80(0, (s_looping_channel_properties *)&input, NULL, false);
    g_51ebe4 = saved_driver;
}
