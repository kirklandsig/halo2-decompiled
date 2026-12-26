// Fire at a target beside the crosshair with a mouse, an assisted gamepad and a tracking-only gamepad.
// All three shots record the target and time. Only the assisted gamepad shot bends towards the target.

#include "../../../src/aim_assist_and_behavior_choice.cpp"
#include "check.h"

s_record_pool *g_object_headers, *g_player_records;
s_tag_instance *g_tag_instances;
s_current_game *g_current_game;
s_game_time_globals *g_game_time_globals;
static bool mouse;
bool port_mouse_aims(long) { return mouse; }
long unit_get_aiming_object(long unit) { return unit; }
real weapon_zoom_level_to_scale(long, short) { return 1.0f; }
bool weapon_is_ready_to_track(long) { return false; }
bool weapon_is_tracking_target(long) { return false; }
long object_get_root(long unit) { return unit; }
bool game_is_team_hostile(short, short) { return true; }
s_object *object_try_get_bounded(long index, dword) { return (s_object *)OBJECT_HEADER(index)->object; }
point3f *object_get_world_position(long, point3f *p)
{
	*p = {};
	return p;
}
real arccosine_clamped(real) { return 0.0f; }
real vector3f_normalize_get_length(vector3f *v)
{
	real length = (real)sqrt(length_sq3f(v));
	if (length)
		scale_vector_by_double(v, 1.0 / length, v);
	return length;
}

/* The camera looks along x. The target lies two units to the side, and the view ray hits nothing. */
short camera_compute_pose(long, point3f *p, vector3f *forward)
{
	*p = {};
	*forward = { 1, 0, 0 };
	return 0;
}
void __stdcall biped_get_autoaim_capsule(point3f *bottom, vector3f *axis, long, real *radius)
{
	*bottom = { 10, 2, 0 };
	*axis = { 0, 0, 1 };
	*radius = 0.5f;
}
bool __stdcall collision_trace_line(long, point3f const *, vector3f const *, long, long, s_collision_test_result *hit)
{
	((s_view_ray_collision *)hit)->point = { 128, 0, 0 };
	return false;
}

static void port_test(void)
{
	static s_player_view player;
	static s_record_pool players, objects;
	static s_object_header headers[3];
	static s_object_view units[3];
	static s_tag_instance tag;
	static byte definition[0x500];
	static s_current_game game;
	static s_game_time_globals time;

	g_current_game = &game;
	g_game_time_globals = &time;
	time.game_time = 17;
	g_player_records = &players;
	players.data = (byte *)&player;
	g_object_headers = &objects;
	objects.data = (byte *)headers;
	for (int i = 0; i < 3; i++)
	{
		headers[i].object = &units[i];
		((s_unit_view *)&units[i])->parent_index = NONE;
	}

	/* Object 0 is the shooter, object 1 its weapon and object 2 the target. */
	g_tag_instances = &tag;
	tag.bytes = definition;
	s_aim_assist_unit_weapons *unit = (s_aim_assist_unit_weapons *)units;
	unit->weapons[0] = 1;
	unit->secondary_weapon_index = NONE;
	s_object_marker_target aim = {};
	aim.object_index = 2;
	aim.marker_index = NONE;
	aim.primary_score = 1.0f;

	/* Try mouse aim, gamepad assistance and gamepad tracking without assistance, in that order. */
	for (int i = 0; i < 3; ++i)
	{
		mouse = i == 0;
		aim.flags = i == 2 ? k_aim_tracking_only : 0;
		player.last_shot_target_index = NONE;
		player.last_shot_target_time = 0;
		point3f origin = {};
		vector3f direction = { 1, 0, 0 };
		bool target_accepted = player_adjust_shot_direction(0, (s_weapon_target_reference *)&aim,
			true, &origin, &direction);
		port_check(target_accepted && player.last_shot_target_index == 2 && player.last_shot_target_time == 17,
			"a full score records the target and time");
		port_check(i == 1 ? direction.j > 0 : direction.j == 0, "only the gamepad shot bends");
	}
}
