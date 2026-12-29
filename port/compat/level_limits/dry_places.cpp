// Tests how many dry places the rain and snow around the camera know. No drop falls inside one, such as the inside of a
// house. A level has a list of them, and the game picks those near the camera for each view. The console has room for 32.
// The PC version has room for 256, and drops fall in the rest.

#include "../../../src/rendering/view_projection_and_weather.cpp"
#include "../network_limits/limits.h"

enum { CONSOLE_ROOM = k_nearby_weather_volume_limit, ROOM = 8 * CONSOLE_ROOM, PLACES = 20000 };

extern real const g_view_fallback_horizontal_fov = 1.0f;
s_frame_storage g_frame_storage;
s_structure_bsp_tag *g_loaded_level_section;
s_local_player_assignments *g_local_player_assignments;
s_random_globals *g_random_seeds;
real g_weather_fade_current = 1.0f, g_weather_elapsed_seconds;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }
bool __fastcall geometry_cache_block_acquire(s_geometry_block_info *, dword) { return true; }

static s_sphere_plane_volume places[PLACES];

/* Returns true if a drop beside the camera goes away in an update that takes no time. Of count places, all near, only the
   one numbered holding holds the drop: it has no plane, so it is a whole sphere. The others have one plane and end below
   the drop. With NONE no place holds it. */
static bool goes_away(long count, long holding)
{
	static s_weather_definition weather;
	static plane3f ground;
	s_weather_particle_volume volume;
	s_weather_particle_block block;
	s_weather_particle_vertex drop;
	s_weather_particle_motion motion;

	memset(&volume, 0, sizeof(volume));
	memset(&block, 0, sizeof(block));
	memset(&drop, 0, sizeof(drop));
	memset(&motion, 0, sizeof(motion));
	ground.k = 1.0f;
	ground.d = -100.0f;
	for (long i = 0; i < count; i++)
	{
		places[i].radius = 1000.0f;
		places[i].count = i != holding;
		places[i].planes = &ground;
	}
	g_loaded_level_section->weather_exclusion_count = count;
	motion.wind_divisor = 1.0f;
	block.count = 1;
	block.vertices = &drop;
	block.particles = &motion;
	volume.blocks = &block;
	told = 0;
	weather_particles_update((byte *)&volume, (byte const *)&weather, 0.0f);
	return motion.age == k_weather_inactive_age;
}

static void port_test(void)
{
	g_loaded_level_section = (s_structure_bsp_tag *)memory_before_a_wall(sizeof(s_structure_bsp_tag));
	g_loaded_level_section->weather_exclusions = places;
	g_local_player_assignments = (s_local_player_assignments *)memory_before_a_wall(sizeof(s_local_player_assignments));
	g_random_seeds = (s_random_globals *)memory_before_a_wall(sizeof(s_random_globals));

	limit_check(!goes_away(0, NONE) && !goes_away(CONSOLE_ROOM, NONE), "a drop outside of all dry places falls");
	limit_check(goes_away(1, 0) && goes_away(CONSOLE_ROOM, CONSOLE_ROOM - 1), "one inside a dry place goes away");
	limit_check(goes_away(ROOM, CONSOLE_ROOM) && goes_away(ROOM, ROOM - 1), "also inside the 33rd and the 256th near the camera");
	limit_check(told == 0, "nothing is said");
	limit_check(goes_away(ROOM + 1, ROOM - 1) && told == 1, "with one more the first 256 count, and the limit is told");
	limit_check(!goes_away(PLACES, PLACES - 1) && told == 1, "so it is with many more");
}
