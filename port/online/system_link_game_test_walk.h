/* port: the system link game test: the players walking in the map, and what a
   client sees of the host's. system_link_game_test.cpp includes this file and
   nothing else does. */

/* ---- in the map: the game time, the host's player walking, and what the
   client sees of it ---- */

/* the runtime's gamepad slots (port/runtime/host_input.h): the host plugs
   a gamepad into the first port once its map is loaded and walks its
   player with the left stick */
extern "C" {
void __attribute__((cdecl)) port_gamepad_connect(int port);
void __attribute__((cdecl)) port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y);
int __attribute__((cdecl)) port_link_test_setting_number(const char *name, int fallback);
}

enum
{
	SAMPLED_PLAYERS = 4,	/* the first four player slots */
	MAXIMUM_SAMPLES = 8192	/* one a frame: over four minutes at 30 a second */
};

/* each frame in the map: the game time and the position of each sampled
   player's unit */
struct s_player_sample
{
	long game_time;
	unsigned int clock;	/* the wall clock, in milliseconds, which every copy on a machine shares */
	long unit_mask;		/* bit i: player i has a unit */
	long seat_mask;		/* bit i: player i's unit rides in something (a vehicle's seat) */
	real position[SAMPLED_PLAYERS][3];
};

/* what the host hands the client after its frames in the map (the file
   host-samples in the shared folder) */
struct s_host_samples
{
	long count;
	long walker;		/* the player whose unit the host's stick moved, or NONE */
	long walker_on_ground;	/* how far (hundredths) it walked on the ground */
	long second;		/* the player the client's stick moved on the host, or NONE */
	long second_on_ground;	/* how far (hundredths) that one walked on the ground there */
	s_player_sample samples[MAXIMUM_SAMPLES];
};

static s_host_samples own_samples;
static s_host_samples host_samples;

/* the game's own calls for an object's place, as its teleporters use them
   on a player's unit (teleporters.cpp): where an object is in the world,
   also when it rides in another (0xb9dd0); taking it off what it stands
   on (0xb9a50) and putting it somewhere (0xb75a0, with the world's up
   vector g_real_math_up3d); and a local player's facing (0x1874b0) */
point3f *object_get_world_position(long object_index, point3f *result);
void __stdcall object_detach_by_type(long unit_index);
struct s_location;
void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool unknown);
void player_control_point_view(long player_index, vector3f const *forward);

/* an object's own data (the header's pointer at 8), or NULL */
static byte *object_data(long object_index)
{
	byte *header = g_object_headers && object_index != NONE ? datum_get_inlined(g_object_headers, object_index) : NULL;
	return header ? *(byte **)(header + 8) : NULL;
}

/* a player's unit, and what that unit rides in (the object's parent at
   0x14, teleporters.h's s_teleporter_object: NONE unless it sits in a
   vehicle's seat); NONE when the player slot is free or has no unit */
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
		*parent = *(long *)(object + 0x14);
	return unit_index;
}

/* the position of a player's unit (the object's position at 0x64, as the
   object code reads it: object_transforms.cpp; for a unit that rides in a
   vehicle that field is its place in the vehicle's frame, and the game's
   own call gives its place in the world); false when the player slot is
   free or has no unit */
static bool player_unit_position(long player_index, real *position)
{
	long parent = NONE;
	long unit_index = player_unit(player_index, &parent);
	if (unit_index == NONE)
		return false;
	if (parent != NONE && object_data(parent))
	{
		point3f world;
		object_get_world_position(unit_index, &world);
		position[0] = world.x;
		position[1] = world.y;
		position[2] = world.z;
		return true;
	}
	memcpy(position, object_data(unit_index) + 0x64, sizeof(real) * 3);
	return true;
}

/* the game's collision ray (0x1697c0, as bipeds.cpp declares it); its
   result starts with the kind of surface hit and the fraction of the ray,
   then the point (s_biped_collision, bipeds.cpp) */
struct s_collision_test_result;
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);

/* each player's unit when last sampled, to see a new one */
static long sampled_units[SAMPLED_PLAYERS] = {NONE, NONE, NONE, NONE};
/* and how many units it had, one after another, since the samples began. A
   long step alone is no new unit: a player who ran on while the network was
   away is that much farther when the news comes */
static long units_had[SAMPLED_PLAYERS];

/* the ground under a player's new unit: a ray from half a unit above its
   position to 20 below, with the flags of the biped's footstep probe
   (0x84000d, bipeds.cpp) and, the unit left out, of its standing probe
   (0x800001) */
static void ground_under(long player_index, long unit_index, const real *position)
{
	static const long flags[2] = {0x84000d, 0x800001};
	printf("%splayer %ld has a new unit 0x%lx at (%.3f %.3f %.3f) at game time %ld:", who, player_index,
		(unsigned long)unit_index, position[0], position[1], position[2], g_game_time_globals ? g_game_time_globals->game_time : -1L);
	for (int k = 0; k < 2; k++)
	{
		point3f start;
		vector3f down;
		start.x = position[0];
		start.y = position[1];
		start.z = position[2] + 0.5f;
		down.i = 0.0f;
		down.j = 0.0f;
		down.k = -20.5f;
		union
		{
			byte bytes[0x100];
			struct { long type; real t; real point[3]; } hit;
		} result;
		memset(&result, 0, sizeof(result));
		bool hit = collision_trace_line(flags[k], &start, &down, unit_index, NONE, (s_collision_test_result *)&result);
		if (hit)
			printf(" ray 0x%lx hits (kind %ld) at z %.3f, %.3f below", (unsigned long)flags[k], result.hit.type,
				result.hit.point[2], position[2] - result.hit.point[2]);
		else
			printf(" ray 0x%lx hits nothing", (unsigned long)flags[k]);
	}
	printf("\n");
	fflush(NULL);
}

static void sample_players(void)
{
	if (own_samples.count >= MAXIMUM_SAMPLES)
		return;
	if (own_samples.count == 0)
		memset(units_had, 0, sizeof(units_had));
	s_player_sample *sample = &own_samples.samples[own_samples.count++];
	memset(sample, 0, sizeof(*sample));
	sample->game_time = g_game_time_globals ? g_game_time_globals->game_time : NONE;
	sample->clock = port_link_test_shared_milliseconds();
	if (samples_by_clock)
	{
		unsigned int now = sample->clock;
		sample->game_time = (long)(now / 100 * 3 + now % 100 * 3 / 100);
	}
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long unit_index = NONE;
		if (player_unit_position(i, sample->position[i]))
		{
			long parent = NONE;
			sample->unit_mask |= 1 << i;
			unit_index = player_unit(i, &parent);
			if (parent != NONE)
				sample->seat_mask |= 1 << i;
			if (unit_index != sampled_units[i])
				ground_under(i, unit_index, sample->position[i]);
			units_had[i] += unit_index != sampled_units[i] || units_had[i] == 0;
		}
		/* a unit lost: the player died; it has none until it
		   comes back */
		if (unit_index == NONE && sampled_units[i] != NONE && own_samples.count >= 2 &&
			(own_samples.samples[own_samples.count - 2].unit_mask & (1 << i)))
		{
			const real *was = own_samples.samples[own_samples.count - 2].position[i];
			printf("%splayer %ld has lost its unit 0x%lx at game time %ld: it was last at (%.3f %.3f %.3f)\n", who, i,
				(unsigned long)sampled_units[i], g_game_time_globals ? g_game_time_globals->game_time : -1L, was[0], was[1], was[2]);
		}
		sampled_units[i] = unit_index;
	}
}

static real separation(const real *a, const real *b)
{
	real dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
	return (real)sqrt((double)(dx * dx + dy * dy + dz * dz));
}

/* how far a unit's position is above what the biped's footstep probe hits
   under it (the ray of ground_under); false when the ray hits nothing */
static bool height_above_ground(long unit_index, const real *position, real *height)
{
	point3f start;
	vector3f down;
	start.x = position[0];
	start.y = position[1];
	start.z = position[2] + 0.5f;
	down.i = 0.0f;
	down.j = 0.0f;
	down.k = -20.5f;
	union
	{
		byte bytes[0x100];
		struct { long type; real t; real point[3]; } hit;
	} result;
	memset(&result, 0, sizeof(result));
	if (!collision_trace_line(0x84000d, &start, &down, unit_index, NONE, (s_collision_test_result *)&result))
		return false;
	*height = position[2] - result.hit.point[2];
	return true;
}

/* no player hangs in the air: a unit that has not moved for the last
   second of this copy's frames in the map must have the ground within half
   a unit under it. Called right after those frames, while the world is as
   the last sample has it. (A player can stop just past the top of a jump
   and stay there, README.md's stop 9; the walking checks do not see
   that. The reason: the physics library puts
   the player's island to sleep at the top of a standing jump when its
   gamepad does nothing at all, as retail's code does, and only the stick
   wakes it; the actions now step after each jump, so a player still
   hanging here is one its own stick did not wake.) */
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

/* how far a player's unit went across: the length of its path in x and
   y, from sample to sample, leaving out steps of more than half a unit (a
   new unit, a spawn somewhere else) and gaps without a unit; on the ground
   only, it counts only the steps that rise or drop no more than they go
   across (as a walk up or down a slope does, not a fall) */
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
			real flat_here[3] = {here[0], here[1], 0.0f}, flat_last[3] = {last[0], last[1], 0.0f};
			real step = separation(flat_here, flat_last);
			real rise = here[2] - last[2];
			if (step <= 0.5f && (!on_ground || (rise < 0.0f ? -rise : rise) <= step + 0.01f))
				result += step;
		}
		last = here;
	}
	return result;
}

/* how far a player's units fell in all (the drops in z from sample to
   sample, under the same rule) and how many units it had (a new one after
   a gap or a jump) */
static real fallen(const s_host_samples *samples, long player_index, long *units)
{
	const real *last = NULL;
	real result = 0.0f;
	*units = 0;
	for (long i = 0; i < samples->count; i++)
	{
		const s_player_sample *sample = &samples->samples[i];
		if (!(sample->unit_mask & (1 << player_index)))
		{
			last = NULL;
			continue;
		}
		const real *here = sample->position[player_index];
		if (!last || separation(here, last) > 0.5f)
			++*units;
		else if (here[2] < last[2])
			result += last[2] - here[2];
		last = here;
	}
	return result;
}

/* how many of a player's samples have its unit in a seat, and how far it
   went across while it sat (the steps between two such samples, of half a
   unit at most, as walked counts them) */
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
			real flat_here[3] = {here[0], here[1], 0.0f}, flat_last[3] = {last[0], last[1], 0.0f};
			real step = separation(flat_here, flat_last);
			if (step <= 0.5f)
				*rode += step;
		}
		last = here;
	}
	return count;
}

/* where a player's unit is here and on the host: of this copy's samples in
   which it has a unit, how many have one on the host within a quarter
   second either side (8 ticks) and how many of those lie within 0.25 of
   one of the host's positions in that window; the farthest such nearest
   distance (a quarter second is 8 ticks of 1/30 s) */
static void compare_with_host(long player_index, long *common, long *near, real *worst)
{
	const long window = 8;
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

/* the game time and the length of a tick (g_game_time_globals), and the simulation
   world (g_simulation_shared_game, simulation_view_records.h): the game's mode
   (g_current_game_options, 2/3 a synchronous client/host, 4/5 a distributed
   client/host), the world's state (simulation_world_initialize 0x68c00 maps the
   modes to 3, 2, 5, 4) and step (4 when it runs, simulation_is_running 0x68250),
   the next block's number (unknown28, simulation_distribute_tick_update 0x684e0), the blocks
   a client has queued from the host (simulation_world_update_queue_push 0x6ab90), the number
   of the last one it queued (unknown1210) and how many it has taken
   (unknown120c, simulation_world_update_queue_pop 0x6ac30), and each view's type, state and
   whether it is established */
static void world_status(const char *label)
{
	c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
	if (!world)
		return;
	printf("%s%s: game time %ld (ticks of %.4f s), objects %ld, mode %d, world state %ld step %ld, next block %ld, queued %ld, last queued %ld, taken %ld, views %ld",
		who, label, g_game_time_globals ? g_game_time_globals->game_time : -1L, g_game_time_globals ? g_game_time_globals->rate : 0.0f,
		g_object_headers ? g_object_headers->actual_count : -1L,
		g_current_game_options ? (int)g_current_game_options->mode : -1,
		world->state, world->connection_state, world->expected_tick_sequence, world->block_count, world->last_queued_update,
		world->first_queued_update, world->view_count);
	for (long i = 0; i < world->view_count && i < 15; i++)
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

/* the host's stick: still for the first second, then forward, right, back
   and left, two seconds each, over and over */
static void host_stick(unsigned int milliseconds, s_pad_state *pad)
{
	static const short directions[4][2] = {{0, 32767}, {32767, 0}, {0, -32767}, {-32767, 0}};
	if (milliseconds >= 1000)
	{
		long phase = (long)((milliseconds - 1000) / 2000) % 4;
		pad->left_x = directions[phase][0];
		pad->left_y = directions[phase][1];
	}
}

/* the client's stick: still for the first second, then right,
   forward, left and back, each pushed for one second and let go for one.
   It pushes half the time the host's does, so the host's player stays the
   one that goes farthest, and in another order, so the two paths differ */
static void client_stick(unsigned int milliseconds, s_pad_state *pad)
{
	static const short directions[4][2] = {{32767, 0}, {0, 32767}, {-32767, 0}, {0, -32767}};
	if (milliseconds >= 1000 && (milliseconds - 1000) % 2000 < 1000)
	{
		long phase = (long)((milliseconds - 1000) / 2000) % 4;
		pad->left_x = directions[phase][0];
		pad->left_y = directions[phase][1];
	}
}

/* the actions (PORT_TEST_ACTIONS, 0 by default): after the
   first ten seconds, which are the walk, each stick is let go and its
   gamepad goes through a cycle of sixteen seconds, over and over: the A
   button, the right trigger held for two seconds (with the left stick
   pushed forward and then back for 0.15 s each, half a second in), the
   right stick down, the left trigger with the stick still down, the stick
   back up, then B, X, Y, the right trigger again, the left stick's
   button, and the white and black buttons. In the game's default layout
   that is a jump, a burst of fire (and a step there and back), a grenade
   at the player's own feet, a melee, a reload, the other weapon and a
   burst from it, a crouch, and the two last buttons. The step is there
   for README.md's stop 9: a standing jump with a gamepad that does
   nothing else can stop at its top, because the physics library puts the
   player's island to sleep there (retail's own code: the island's
   listener swaps the game's deactivator, which keeps a biped in the air
   awake, for the library's plain one after the player's first rest), and
   nothing but the stick wakes it; a person's thumb always does.
   milliseconds counts from the cycle's start */
static void pad_actions(unsigned int milliseconds, s_pad_state *pad)
{
	unsigned int c = milliseconds % 16000;
	if (c < 300)
		pad->analog[0] = 255;
	if (c >= 1500 && c < 1650)
		pad->left_y = 32767;
	if (c >= 1650 && c < 1800)
		pad->left_y = -32767;
	if (c >= 1000 && c < 3000)
		pad->analog[7] = 255;
	if (c >= 3000 && c < 6000)
		pad->right_y = -32767;
	if (c >= 4500 && c < 4800)
		pad->analog[6] = 255;
	if (c >= 6000 && c < 7500)
		pad->right_y = 32767;
	if (c >= 8000 && c < 8300)
		pad->analog[1] = 255;
	if (c >= 9000 && c < 9300)
		pad->analog[2] = 255;
	if (c >= 10000 && c < 10300)
		pad->analog[3] = 255;
	if (c >= 11000 && c < 13000)
		pad->analog[7] = 255;
	if (c >= 13000 && c < 13500)
		pad->buttons |= 0x40;
	if (c >= 14000 && c < 14300)
		pad->analog[5] = 255;
	if (c >= 15000 && c < 15300)
		pad->analog[4] = 255;
}
