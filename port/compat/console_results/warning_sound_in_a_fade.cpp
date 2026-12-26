// port/compat/console_results/warning_sound_in_a_fade.cpp: a warning icon of the HUD that starts to flash while it still
// fades makes no sound (src/new_hud_warning_pulses.cpp). The byte is the count of ticks the fade has left, and the
// console's build asks of it as of a bool, whether it is 0. A compiler that takes the lowest bit for the answer lets the
// sound through at every second tick.
// @only -O2: without optimisation clang takes that bit.

#include "../../../src/new_hud_warning_pulses.cpp"
#include "check.h"

s_new_hud_visibility_view *g_new_hud_state;
s_hud_globals_definition *g_hud_tag_settings;
s_game_time_globals *g_game_time_globals;

static int port_sounds;
long game_time_seconds_to_ticks(real seconds) { return (long)(seconds * 30.0f); }
long sound_play_nonspatial(real, long) { return port_sounds++; }

static int port_sounds_at(int fade_ticks)
{
	static s_new_hud_globals hud;
	static byte settings[sizeof(s_hud_globals_definition)];
	static s_hud_warning_icon_definition icons[1];
	static s_game_time_globals time;
	s_hud_globals_definition *definition = (s_hud_globals_definition *)settings;

	g_new_hud_state = (s_new_hud_visibility_view *)&hud;
	g_hud_tag_settings = definition;
	g_game_time_globals = &time;
	definition->warning_icon_count = 1;
	definition->warning_icons = icons;
	hud.users[0].pulses[0].flash_ticks = 0;
	hud.users[0].pulses[0].fade_ticks = (char)fade_ticks;
	port_sounds = 0;
	new_hud_flash_warning_icon(0, 0, 1, NONE);
	return port_sounds;
}

static void port_test(void)
{
	int heard = 0;

	for (int ticks = 1; ticks <= 20; ticks++)
		heard += port_sounds_at(ticks);
	printf("the sound at %d of 20 ticks of a fade\n", heard);
	port_check(!heard, "no sound while the icon fades");
	port_check(port_sounds_at(0) == 1, "one sound when it does not");
}
