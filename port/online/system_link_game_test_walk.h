/* port: This file drives the players' walks in a system link game and checks
   how the walks appear on each copy. Start with host_stick and client_stick
   for the gamepad movements. Each frame, sample_players records the positions
   of the players' units. walked measures a path and compare_with_host compares
   a client's positions with the host's. pad_actions supplies the plain actions
   after the walk. The placement and shooting tests share collision_ray
   and ground_at here. The later headers also find a player's unit with
   player_unit and its place with player_unit_position. world_status prints
   a line on the game world. full_house_test.cpp includes this file too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_WALK_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_WALK_H

#include "collision_result.h"
#include "gamepad_buttons.h"
#include "unit_record.h"

/* the runtime's gamepad slots (port/runtime/host_input.h): each copy plugs a
   gamepad into the first port once its map is loaded, and walks its own player
   with the left stick */
extern "C" {
void __attribute__((cdecl)) port_gamepad_connect(int port);
void __attribute__((cdecl)) port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y);
}

enum
{
	TICKS_A_SECOND = 30,
	SAMPLED_PLAYERS = 4,	/* the first four player slots */
	MAXIMUM_SAMPLES = 8192	/* one a frame: four and a half minutes at 30 a second. A longer game is judged by its beginning */
};

/* where each sampled player's unit is in one frame in the map */
struct s_player_sample
{
	long game_time;		/* in ticks, or by the clock (samples_by_clock) */
	unsigned int clock;	/* the wall clock, in milliseconds, which every copy on a machine shares */
	long unit_mask;		/* bit i: player i has a unit */
	long seat_mask;		/* bit i: player i's unit sits in a vehicle */
	real position[SAMPLED_PLAYERS][3];
};

/* a copy's samples, as the host hands them to the clients after its frames in
   the map (the file host-samples in the shared folder) */
struct s_host_samples
{
	long count;
	long walker;		/* the player whose unit the host's stick moved, or NONE */
	long walker_on_ground;	/* how far it walked on the ground, in hundredths */
	/* The host writes these two words for the first client that passed the walk
	   check. Readers skip them (SAMPLE_HEAD in poor_network_test.py). */
	long second;		/* player slot, or NONE */
	long second_on_ground;	/* how far that one walked on the ground there */
	s_player_sample samples[MAXIMUM_SAMPLES];
};

static s_host_samples own_samples;
static s_host_samples host_samples;

/* the game's own calls that move a player's unit, as its teleporters use them
   (teleporters.cpp): where an object is in the world, also when it rides in
   another; detaching it from its parent; putting it somewhere (upright with
   g_real_math_up3d); and which way a local player faces */
point3f *object_get_world_position(long object_index, point3f *result);
void __stdcall object_detach_by_type(long object_index);
struct s_location;
void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool unknown);
void player_control_point_view(long user_index, vector3f const *forward);

/* Return the object's common data (s_object_common_datum) followed by the
   fields specific to its kind, or NULL if the object is missing. */
static byte *object_data(long object_index)
{
	byte *header = g_object_headers && object_index != NONE ? datum_get_inlined(g_object_headers, object_index) : NULL;
	return header ? (byte *)((s_object_header_datum *)header)->object : NULL;
}

/* a player's unit, or NONE when the player slot is free or has no unit; parent
   gets the vehicle in which that unit sits, or NONE */
static long player_unit(long player_index, long *parent)
{
	if (parent)
		*parent = NONE;
	if (!g_player_records || !g_object_headers)
		return NONE;
	byte *player = datum_get_absolute_inlined(g_player_records, player_index);
	if (!player)
		return NONE;
	long unit_index = ((s_player_datum *)player)->unit_index;
	byte *object = object_data(unit_index);
	if (!object)
		return NONE;
	if (parent)
		*parent = ((s_object_common_datum *)object)->parent_index;
	return unit_index;
}

/* Copies an object's world coordinates, including the movement of any vehicle it rides in. */
static void copy_world_position(long object, real *position)
{
	point3f world;
	object_get_world_position(object, &world);
	position[0] = world.x;
	position[1] = world.y;
	position[2] = world.z;
}

/* Copy the position stored on the unit itself, relative to its parent if it has one. */
static void copy_local_position(long unit_index, real *position)
{
	memcpy(position, &((s_object_common_datum *)object_data(unit_index))->position, sizeof(real) * 3);
}

/* Return the unit and its position on foot, or NONE without looking up a rider's world position. */
static long player_unit_on_foot(long player_index, real *position)
{
	long parent;
	long unit_index = player_unit(player_index, &parent);
	if (unit_index == NONE || parent != NONE)
		return NONE;
	copy_local_position(unit_index, position);
	return unit_index;
}

/* where a player's unit is in the world; false when the player slot is free or
   has no unit. The position a riding unit has of its own is its place in the
   vehicle, so the game is asked for that one. Optional outputs receive the
   unit and vehicle indices, or NONE when missing. */
static bool player_unit_position(long player_index, real *position, long *unit_out = NULL, long *parent_out = NULL)
{
	long parent = NONE;
	long unit_index = player_unit(player_index, &parent);
	if (unit_out)
		*unit_out = unit_index;
	if (parent_out)
		*parent_out = parent;
	if (unit_index == NONE)
		return false;
	if (parent != NONE && object_data(parent))
		copy_world_position(unit_index, position);
	else
		copy_local_position(unit_index, position);
	return true;
}

/* the game's collision ray (0x1697c0). Its result (s_collision_test_result,
   collision_result.h) begins with the kind of thing hit, how far along the
   ray that is (0 to 1), and the point */
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long other_ignored_object_index, s_collision_test_result *result);

/* A biped normally uses the footstep mask to probe the ground. It can also
   use a level-only ray on a two-sided surface. A projectile can also strike
   the edge of a turret platform (projectile_path_has_collision). */
static const long FOOTSTEP_RAY = k_collision_pathfinding_mask;
static const long STANDING_RAY = k_collision_level_flag | k_collision_entering_solid_flag;
static const long SHOT_RAY = k_collision_shot_mask;

struct s_ray_hit
{
	long type;		/* the kind of hit (e_collision_hit, collision_flags.h) */
	real t;			/* how far along the ray, 0 to 1 */
	real point[3];
	long object_index;	/* what was hit, or NONE for the level */
};

/* Returns true on a hit and fills the requested height and hit details.
   Pass NONE for either object the ray need not ignore. */
static bool collision_ray(long flags, const point3f *from, const vector3f *along, long ignore_object, long ignore_unit, real *hit_z,
	s_ray_hit *what = NULL)
{
	s_collision_test_result result = {};
	bool hit = collision_trace_line(flags, from, along, ignore_object, ignore_unit, &result);
	if (hit && hit_z)
		*hit_z = result.point.z;
	if (hit && what)
	{
		what->type = result.type;
		what->t = result.t;
		memcpy(what->point, result.point.n, sizeof(what->point));
		what->object_index = result.type == _collision_hit_object ? result.struck_object_index : NONE;
	}
	return hit;
}

/* Looks for ground from 1 above a placement to 4 below it, optionally
   ignoring the unit being measured. Returns false on a miss. */
static bool ground_at(real x, real y, real z, real *ground_z, long ignore_object = NONE)
{
	point3f from = {x, y, z + 1.0f};
	vector3f down = {0.0f, 0.0f, -5.0f};
	return collision_ray(FOOTSTEP_RAY, &from, &down, ignore_object, NONE, ground_z);
}

/* Probes farther down than ground_at so the walk can report a unit hanging
   above the ground. Returns the kind and height of the hit when there is one. */
static bool probe_under_unit(long flags, long unit_index, const real *position, s_ray_hit *hit)
{
	point3f start = {position[0], position[1], position[2] + 0.5f};
	vector3f down = {0.0f, 0.0f, -20.5f};
	return collision_ray(flags, &start, &down, unit_index, NONE, NULL, hit);
}

/* each player's unit in the last sample, to see a new one */
static long sampled_units[SAMPLED_PLAYERS] = {NONE, NONE, NONE, NONE};
/* how many units each player had, one after another, since the samples began.
   The units are counted and not the long steps: a player who ran on while the
   network was away is a long step farther when the news comes */
static long units_had[SAMPLED_PLAYERS];

/* prints what lies under a player's new unit: a ray from 0.5 above its position
   to 20 below, with the two masks a biped can use to probe the ground
   (bipeds.cpp) */
static void report_ground_under(long player_index, long unit_index, const real *position)
{
	static const long flags[2] = {FOOTSTEP_RAY, STANDING_RAY};
	printf("%splayer %ld has a new unit 0x%lx at (%.3f %.3f %.3f) at game time %ld:", who, player_index,
		(unsigned long)unit_index, position[0], position[1], position[2], game_ticks());
	for (int k = 0; k < 2; k++)
	{
		s_ray_hit hit;
		if (probe_under_unit(flags[k], unit_index, position, &hit))
			printf(" ray 0x%lx hits (kind %ld) at z %.3f, %.3f below", (unsigned long)flags[k], hit.type,
				hit.point[2], position[2] - hit.point[2]);
		else
			printf(" ray 0x%lx hits nothing", (unsigned long)flags[k]);
	}
	printf("\n");
	fflush(NULL);
}

/* takes this frame's sample, and says who has a new unit and who has lost one.
   When there is no more room it says so, and takes no more */
static void sample_players(void)
{
	if (own_samples.count >= MAXIMUM_SAMPLES)
		return;
	if (own_samples.count == 0)
		memset(units_had, 0, sizeof(units_had));
	s_player_sample *sample = &own_samples.samples[own_samples.count++];
	memset(sample, 0, sizeof(*sample));
	sample->game_time = game_ticks();
	sample->clock = port_link_test_shared_milliseconds();
	if (samples_by_clock)
	{
		/* Split before multiplying so even the last millisecond before wrap
		   fits in 32 bits. The standalone test has no 64-bit division helper. */
		unsigned int seconds = sample->clock / 1000;
		unsigned int milliseconds = sample->clock % 1000;
		sample->game_time = (long)(seconds * TICKS_A_SECOND + milliseconds * TICKS_A_SECOND / 1000);
	}
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long unit_index, parent;
		if (player_unit_position(i, sample->position[i], &unit_index, &parent))
		{
			sample->unit_mask |= 1 << i;
			if (parent != NONE)
				sample->seat_mask |= 1 << i;
			if (unit_index != sampled_units[i])
				report_ground_under(i, unit_index, sample->position[i]);
			units_had[i] += unit_index != sampled_units[i] || units_had[i] == 0;
		}
		/* the player died, and has no unit until it comes back */
		if (unit_index == NONE && sampled_units[i] != NONE && own_samples.count >= 2 &&
			(own_samples.samples[own_samples.count - 2].unit_mask & (1 << i)))
		{
			const real *was = own_samples.samples[own_samples.count - 2].position[i];
			printf("%splayer %ld has lost its unit 0x%lx at game time %ld: it was last at (%.3f %.3f %.3f)\n", who, i,
				(unsigned long)sampled_units[i], game_ticks(), was[0], was[1], was[2]);
		}
		sampled_units[i] = unit_index;
	}
	if (own_samples.count == MAXIMUM_SAMPLES)
		printf("%sthe samples are full at game time %ld: what is checked of the players' walks and places ends here\n", who,
			sample->game_time);
}

/* Distance between two positions or two velocities in three dimensions. */
static real separation(const real *a, const real *b)
{
	real dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
	return (real)sqrt((double)(dx * dx + dy * dy + dz * dz));
}

/* how far a unit's position is above the ground, by the footstep probe's ray
   (report_ground_under); false when the ray hits nothing */
static bool height_above_ground(long unit_index, const real *position, real *height)
{
	s_ray_hit hit;
	if (!probe_under_unit(FOOTSTEP_RAY, unit_index, position, &hit))
		return false;
	*height = position[2] - hit.point[2];
	return true;
}

/* Checks that a player who stays still and ends on foot has ground within
   half a unit below it. All 31 of the last samples must show a unit within
   0.05 of its final position. Only the last sample decides whether it sits
   in a vehicle. At 30 frames a second the samples span one second.
   Call this just after the frames in the map, while the world still matches
   the last sample. If the sample buffer fills earlier, the check uses the
   last recorded positions against the world at the end.
   A player can stop just past the top of a jump and stay there. The walking
   checks miss this (docs/system_link_game.md, "What can stop a game or a player").
   The actions include a step after each jump, so a player still hanging here
   is one that its own stick does not wake. */
static void none_hangs(void)
{
	if (own_samples.count < 31)
		return;
	const s_player_sample *last = &own_samples.samples[own_samples.count - 1];
	long hanging = 0;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		bool still = sampled_units[i] != NONE;
		for (long k = own_samples.count - 31; still && k < own_samples.count; k++)
		{
			const s_player_sample *sample = &own_samples.samples[k];
			still = (sample->unit_mask & (1 << i)) && separation(sample->position[i], last->position[i]) <= 0.05f;
		}
		if (!still)
			continue;
		if (last->seat_mask & (1 << i))
		{
			printf("%splayer %ld sits still in a vehicle's seat\n", who, i);
			continue;
		}
		real height = 0.0f;
		bool ground = height_above_ground(sampled_units[i], last->position[i], &height);
		if (ground && height <= 0.5f)
			printf("%splayer %ld stands still %.3f above the ground under it\n", who, i, height);
		else
		{
			++hanging;
			if (ground)
				printf("%sstop: player %ld stands still %.3f above the ground under it: it hangs in the air\n", who, i, height);
			else
				printf("%sstop: player %ld stands still with no ground within 20 under it: it hangs in the air\n", who, i);
		}
	}
	check(hanging == 0, "no player hangs in the air (a unit that stood still for the last second has the ground within 0.5 under it)");
}

static const real MAXIMUM_STEP = 0.5f;	/* a longer step may be a new unit or a delayed update */

/* Measures a step across the map, ignoring any rise or fall. */
static real horizontal_step(const real *here, const real *last)
{
	real dx = here[0] - last[0], dy = here[1] - last[1];
	return (real)sqrt((double)(dx * dx + dy * dy));
}

/* Returns the length of the player's path in x and y between consecutive
   samples that have a unit. Skip horizontal steps over 0.5. A new unit can
   appear elsewhere, and a delayed network update can also give a long step.
   With on_ground, count a step only if its rise or drop is at most its
   horizontal length plus 0.01. This allows slopes and excludes steep falls. */
static real walked(const s_host_samples *samples, long player_index, bool on_ground)
{
	const real *last = NULL;
	real result = 0.0f;
	for (long i = 0; i < samples->count; i++)
	{
		const s_player_sample *sample = &samples->samples[i];
		if (!(sample->unit_mask & (1 << player_index)))
		{
			last = NULL;
			continue;
		}
		const real *here = sample->position[player_index];
		if (last)
		{
			real step = horizontal_step(here, last);
			real rise = here[2] - last[2];
			if (step <= MAXIMUM_STEP && (!on_ground || (rise < 0.0f ? -rise : rise) <= step + 0.01f))
				result += step;
		}
		last = here;
	}
	return result;
}

/* Returns the total drop in z over consecutive samples whose positions
   are at most 0.5 apart in three dimensions. A gap or longer step starts
   another run of samples. The run count estimates how many units the
   player had, but a delayed update can also start a run. */
static real fallen(const s_host_samples *samples, long player_index, long *sample_runs)
{
	const real *last = NULL;
	real result = 0.0f;
	*sample_runs = 0;
	for (long i = 0; i < samples->count; i++)
	{
		const s_player_sample *sample = &samples->samples[i];
		if (!(sample->unit_mask & (1 << player_index)))
		{
			last = NULL;
			continue;
		}
		const real *here = sample->position[player_index];
		if (!last || separation(here, last) > MAXIMUM_STEP)
			++*sample_runs;
		else if (here[2] < last[2])
			result += last[2] - here[2];
		last = here;
	}
	return result;
}

/* how many of a player's samples have its unit in a seat; rode gets how far it
   went across while it sat, counted as walked does */
static long seated_samples(const s_host_samples *samples, long player_index, real *rode)
{
	const real *last = NULL;
	long count = 0;
	*rode = 0.0f;
	for (long i = 0; i < samples->count; i++)
	{
		const s_player_sample *sample = &samples->samples[i];
		if (!(sample->unit_mask & sample->seat_mask & (1 << player_index)))
		{
			last = NULL;
			continue;
		}
		const real *here = sample->position[player_index];
		++count;
		if (last)
		{
			real step = horizontal_step(here, last);
			if (step <= MAXIMUM_STEP)
				*rode += step;
		}
		last = here;
	}
	return count;
}

/* Compares this copy's positions for one player with the host's.
   For each sample with a unit, find the closest position the host records
   for that player's unit within eight ticks before or after the sample.
   common counts samples with a match. near counts matches at most 0.25
   apart. worst is the greatest distance among the matches. */
static void compare_with_host(long player_index, long *common, long *near, real *worst)
{
	const long window = 8;	/* ticks on either side, about 0.27 seconds each way */
	*common = 0;
	*near = 0;
	*worst = 0.0f;
	long first = 0;
	for (long i = 0; i < own_samples.count; i++)
	{
		const s_player_sample *mine = &own_samples.samples[i];
		if (!(mine->unit_mask & (1 << player_index)))
			continue;
		while (first < host_samples.count && host_samples.samples[first].game_time < mine->game_time - window)
			first++;
		real best = -1.0f;
		for (long j = first; j < host_samples.count && host_samples.samples[j].game_time <= mine->game_time + window; j++)
		{
			const s_player_sample *theirs = &host_samples.samples[j];
			if (!(theirs->unit_mask & (1 << player_index)))
				continue;
			real d = separation(mine->position[player_index], theirs->position[player_index]);
			if (best < 0.0f || d < best)
				best = d;
		}
		if (best < 0.0f)
			continue;
		++*common;
		if (best <= 0.25f)
			++*near;
		if (best > *worst)
			*worst = best;
	}
}

/* Prints one line about the game world and the players' positions.
   It gives the time, object count, mode (4 for a client, 5 for the host),
   world state and connection step. Step 4 means the connection is running.
   The simulation also needs initialization, a running game, an active level
   section and no halt (simulation_is_running 0x68250).
   It also gives the next tick to produce or consume, the number of queued
   blocks, the last tick added and the next tick to take from the queue.
   The last of these appears under "taken". The host's views are of its
   clients. A client's view is of the host. */
static void world_status(const char *label)
{
	c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
	if (!world)
		return;
	printf("%s%s: game time %ld (ticks of %.4f s), objects %ld, mode %d, world state %ld step %ld, next block %ld, queued %ld, last queued %ld, taken %ld, views %ld",
		who, label, game_ticks(), g_game_time_globals ? g_game_time_globals->seconds_per_tick : 0.0f,
		g_object_headers ? g_object_headers->actual_count : -1L,
		g_current_game ? (int)g_current_game->simulation_mode : -1,
		world->role, world->connection_state, world->expected_tick_sequence, world->block_count, world->last_queued_update,
		world->first_queued_update, world->view_count);
	for (long i = 0; i < world->view_count && i < k_machine_mask_bits - 1; i++)
	{
		c_simulation_view *view = world->views[i];
		if (view)
			printf(" [type %d state %ld %s]", (int)view->type, view->state,
				view->established() ? "established" : "not established");
	}
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		real position[3];
		if (player_unit_position(i, position))
			printf("; player %ld at (%.3f %.3f %.3f)", i, position[0], position[1], position[2]);
	}
	printf("\n");
	fflush(NULL);
}

/* a gamepad's state for one frame, as port_gamepad_set_state takes it */
struct s_pad_state
{
	unsigned short buttons;
	unsigned char analog[8];
	short left_x, left_y, right_x, right_y;
};

/* bits of buttons: the sticks pressed as buttons */
enum { LEFT_STICK_IN = 0x40, RIGHT_STICK_IN = 0x80 };

enum { WALK_START_MS = 1000, WALK_DIRECTION_MS = 2000 };

/* Set the left stick for the current two-second stretch of the walk. */
static void set_walk_direction(unsigned int milliseconds, const short directions[4][2], s_pad_state *pad)
{
	unsigned int phase = (milliseconds - WALK_START_MS) / WALK_DIRECTION_MS % 4;
	pad->left_x = directions[phase][0];
	pad->left_y = directions[phase][1];
}

/* the host's stick, milliseconds into the walk: still for the first second, then
   forward, right, back and left, two seconds each, over and over */
static void host_stick(unsigned int milliseconds, s_pad_state *pad)
{
	static const short directions[4][2] = {{0, 32767}, {32767, 0}, {0, -32767}, {-32767, 0}};
	if (milliseconds >= WALK_START_MS)
		set_walk_direction(milliseconds, directions, pad);
}

/* a client's stick: still for the first second, then right, forward, left and
   back, each pushed for one second and let go for one. That is half the time
   of the host's, whose player so goes farthest, and another order, so that the
   paths differ */
static void client_stick(unsigned int milliseconds, s_pad_state *pad)
{
	static const short directions[4][2] = {{32767, 0}, {0, 32767}, {-32767, 0}, {0, -32767}};
	if (milliseconds >= WALK_START_MS && (milliseconds - WALK_START_MS) % WALK_DIRECTION_MS < WALK_DIRECTION_MS / 2)
		set_walk_direction(milliseconds, directions, pad);
}

/* Sets the gamepad for the plain actions (PORT_TEST_ACTIONS 1) after the
   ten-second walk. The actions use the game's default button layout and
   repeat every sixteen seconds. milliseconds counts from the end of the
   walk, with 15500 added on a client. It continues through later cycles.
   The short step forward and back wakes a player who hangs at the top of
   a jump (docs/system_link_game.md, "What can stop a game or a player").
   The physics library can put the player's body to sleep there, and only
   moving the stick wakes it, as a thumb would.
   When the body first goes to sleep, the island listener replaces the game's
   deactivator with a shared one. When the body wakes, the listener replaces
   the shared one with the library's ordinary motion deactivator. The latter
   lacks the game's rule that keeps an airborne biped awake. */
static void pad_actions(unsigned int milliseconds, s_pad_state *pad)
{
	unsigned int c = milliseconds % 16000;
	if (c < 300)
		pad->analog[_gamepad_button_a] = 255;	/* a jump */
	if (c >= 1500 && c < 1650)
		pad->left_y = 32767;		/* the step there */
	if (c >= 1650 && c < 1800)
		pad->left_y = -32767;		/* and back */
	if (c >= 1000 && c < 3000)
		pad->analog[_gamepad_button_right_trigger] = 255;	/* a burst of fire */
	if (c >= 3000 && c < 6000)
		pad->right_y = -32767;		/* the look goes down */
	if (c >= 4500 && c < 4800)
		pad->analog[_gamepad_button_left_trigger] = 255;	/* a grenade at the player's own feet */
	if (c >= 6000 && c < 7500)
		pad->right_y = 32767;		/* the look goes up again */
	if (c >= 8000 && c < 8300)
		pad->analog[_gamepad_button_b] = 255;	/* a blow */
	if (c >= 9000 && c < 9300)
		pad->analog[_gamepad_button_x] = 255;	/* a reload */
	if (c >= 10000 && c < 10300)
		pad->analog[_gamepad_button_y] = 255;	/* the other weapon */
	if (c >= 11000 && c < 13000)
		pad->analog[_gamepad_button_right_trigger] = 255;	/* a burst from it */
	if (c >= 13000 && c < 13500)
		pad->buttons |= LEFT_STICK_IN;	/* a crouch */
	if (c >= 14000 && c < 14300)
		pad->analog[_gamepad_button_white] = 255;	/* the radio */
	if (c >= 15000 && c < 15300)
		pad->analog[_gamepad_button_black] = 255;	/* the other kind of grenade */
}

#endif
