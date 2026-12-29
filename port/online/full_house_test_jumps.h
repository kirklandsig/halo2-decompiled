/* port: Measure sudden changes of motion on each copy's screen in the full
   house. Start at jumps_frame for players on foot and jumps_of_a_drive for
   vehicles. full_house_test.cpp and full_house_plans_test.cpp include this file.

   Each time the tick changes, a copy checks how far each player on foot
   moves across the screen's world along the ground. A player runs at most
   0.08 units per tick. The test counts a jump above 0.25 units per tick
   (JUMP_STEP).

   A vehicle can travel much faster. The test compares its horizontal
   motion per tick with that of the previous interval. A change of at least
   0.2 units per tick (JUMP_VEHICLE) counts as a jump. This can happen when
   the vehicle hits something or the game corrects its position.
   Both checks use the average motion per tick when several ticks pass
   between looks. They skip intervals longer than JUMP_TICKS.

   How the game puts them right: a client moves another's player at once when
   it is more than 0.2 off (0.8 when dying, 1.5 for a lethal hit), and draws the way there smoothly
   when that is not more than 1 (simulation_object_choose_correction 0xa9f70,
   simulation_object_move_at_once 0xaab40). It moves another player's vehicle
   at once for errors above 0.2. For errors of 0.2 or less it steers if the
   update includes a linear or angular velocity.
   For a vehicle controlled here it ignores errors up to 8 and moves it at
   once for larger errors. It draws the vehicle where it is.

   DIR/NAME-jumps has a line for each jump: the clock that all copies share, the
   player, whose jump it is (JUMP_OTHERS and so on below), its size, and the places
   it went from and to. The size is a distance for a player on foot, and the
   change of motion per tick for a vehicle. A separate line with zero
   distance marks a player the test moves on purpose. The last line counts
   comparisons for players on foot on other machines, players on foot on
   this machine, drivers on other machines and drivers on this machine,
   in that order. A comparison counts once even if several ticks pass
   between looks. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_JUMPS_H
#define PORT_ONLINE_FULL_HOUSE_TEST_JUMPS_H

bool simulation_object_get_smoothed_position(long index, vector3f *position);

enum
{
	JUMP_NOTES = 20000,		/* the room for lines */
	JUMP_BYTES_PER_LINE = 100,
	JUMP_TICKS = 4			/* two looks that are more ticks apart are not held against each other */
};
static const real JUMP_STEP = 0.25f;	/* in one tick, on the ground: three times a run */
static const real JUMP_VEHICLE = 0.2f;	/* a change in a vehicle's way from one tick to the next that counts as a jump */

/* whose jump it is */
enum
{
	JUMP_OTHERS,			/* another's player, */
	JUMP_OWN,			/* one of this copy's, */
	JUMP_PUT,			/* one that the test moved, */
	JUMP_OTHERS_VEHICLE,		/* another's vehicle, */
	JUMP_OWN_VEHICLE		/* and an own driver's */
};

static struct { unsigned int clock; long player; long whose; real step; real from[3]; real to[3]; } jump_notes[JUMP_NOTES];
static long jump_count;
static struct { long others_on_foot, own_on_foot, others_driving, own_driving; } jump_comparisons;
static struct { long vehicle; bool has_way; real at[3]; real way[2]; } jump_drives[PLAYERS];
static real jump_way_own, jump_way_others;	/* distances driven by local and remote players over the intervals compared */
static real jump_fastest;			/* greatest distance per tick without a jump */
static real jump_last[PLAYERS][3];
static long jump_unit[PLAYERS];
static long jump_game_time;

/* where this copy draws a player on foot */
static bool drawn_place(long player, long *unit, real *place)
{
	long parent = NONE;
	*unit = player_unit(player, &parent);
	if (*unit == NONE || parent != NONE || !player_unit_position(player, place))
		return false;
	vector3f shown;
	if (simulation_object_get_smoothed_position(*unit, &shown))
	{
		place[0] = shown.i;
		place[1] = shown.j;
		place[2] = shown.k;
	}
	return true;
}

static void jump_note(long player, long whose, real step, const real *from, const real *to)
{
	if (jump_count >= JUMP_NOTES)
		return;
	auto &note = jump_notes[jump_count];
	note.clock = port_link_test_shared_milliseconds();
	note.player = player;
	note.whose = whose;
	note.step = step;
	memcpy(note.from, from, sizeof(note.from));
	memcpy(note.to, to, sizeof(note.to));
	jump_count++;
}

/* the vehicle that a player drives, or NONE */
static long driven_by(long player)
{
	long parent = NONE, unit = player_unit(player, &parent);
	const s_unit_record *vehicle = unit != NONE && parent != NONE ? unit_data(parent) : NULL;
	return vehicle && vehicle->object_type == _object_kind_vehicle && vehicle->driver_index == unit ? parent : NONE;
}

/* Measure the horizontal change in position or velocity. Jump thresholds use
   single precision throughout. The walk test's horizontal_step uses sqrt in double precision. */
static real jump_horizontal_step(const real *now, const real *last)
{
	real x = now[0] - last[0], y = now[1] - last[1];
	return sqrtf(x * x + y * y);
}

/* Checks the vehicle this player drives, if any, passed ticks after the
   last look. A change in motion per tick of JUMP_VEHICLE or more counts
   as a jump. The first interval supplies the motion for the next comparison.
   Only intervals with a comparison count toward the distance driven and
   the greatest speed without a jump (jump_fastest). */
static void jumps_of_a_drive(long player, long passed)
{
	long vehicle = driven_by(player);
	auto &drive = jump_drives[player];
	bool own = (house_samples.own_mask >> player & 1) != 0;
	bool looked = vehicle != NONE && drive.vehicle == vehicle && passed > 0 && passed <= JUMP_TICKS;
	drive.vehicle = vehicle;
	if (vehicle == NONE)
	{
		drive.has_way = false;
		return;
	}
	point3f middle;
	object_get_world_position(vehicle, &middle);
	real at[3] = {middle.x, middle.y, middle.z}, way[2] = {0.0f, 0.0f};
	if (looked)
	{
		way[0] = (at[0] - drive.at[0]) / (real)passed;
		way[1] = (at[1] - drive.at[1]) / (real)passed;
		if (drive.has_way)
		{
			real step = jump_horizontal_step(way, drive.way);
			real went = sqrtf(way[0] * way[0] + way[1] * way[1]);
			(own ? jump_comparisons.own_driving : jump_comparisons.others_driving)++;
			(own ? jump_way_own : jump_way_others) += went * (real)passed;
			if (step < JUMP_VEHICLE && went > jump_fastest)
				jump_fastest = went;
			if (step >= JUMP_VEHICLE)
				jump_note(player, own ? JUMP_OWN_VEHICLE : JUMP_OTHERS_VEHICLE, step, drive.at, at);
		}
	}
	drive.has_way = looked;
	memcpy(drive.at, at, sizeof(at));
	memcpy(drive.way, way, sizeof(way));
}

/* one frame in the map: each player, once when the tick changes */
static void jumps_frame(void)
{
	long now = game_ticks(), passed = now - jump_game_time;
	if (!passed)
		return;
	jump_game_time = now;
	for (long i = 0; i < PLAYERS; i++)
	{
		long unit;
		real place[3];
		static unsigned int put_at[PLAYERS];
		if (objective_put_at[i] != put_at[i] && player_unit_position(i, place))
		{
			put_at[i] = objective_put_at[i];
			jump_note(i, JUMP_PUT, 0.0f, place, place);
		}
		jumps_of_a_drive(i, passed);
		if (!drawn_place(i, &unit, place))
		{
			jump_unit[i] = NONE;
			continue;
		}
		bool own = (house_samples.own_mask >> i & 1) != 0;
		/* a copy that did several ticks at once drew only the last */
		if (jump_unit[i] == unit && passed > 0 && passed <= JUMP_TICKS)
		{
			real step = jump_horizontal_step(place, jump_last[i]);
			(own ? jump_comparisons.own_on_foot : jump_comparisons.others_on_foot)++;
			if (step > JUMP_STEP * (real)passed)
				jump_note(i, own ? JUMP_OWN : JUMP_OTHERS, step, jump_last[i], place);
		}
		jump_unit[i] = unit;
		memcpy(jump_last[i], place, sizeof(place));
	}
}

static void jumps_anew(void)
{
	jump_count = 0;
	memset(&jump_comparisons, 0, sizeof(jump_comparisons));
	jump_way_own = jump_way_others = jump_fastest = 0.0f;
	for (long i = 0; i < PLAYERS; i++)
		jump_unit[i] = jump_drives[i].vehicle = NONE;
}

static void jumps_end(const char *directory)
{
	static char text[(JUMP_NOTES + 1) * JUMP_BYTES_PER_LINE];
	char file[1024];
	int at = 0;
	for (long i = 0; i < jump_count; i++)
		at += sprintf(text + at, "%u %ld %ld %.3f %.2f %.2f %.2f %.2f %.2f %.2f\n", jump_notes[i].clock, jump_notes[i].player, jump_notes[i].whose,
			jump_notes[i].step, jump_notes[i].from[0], jump_notes[i].from[1], jump_notes[i].from[2], jump_notes[i].to[0], jump_notes[i].to[1],
			jump_notes[i].to[2]);
	at += sprintf(text + at, "0 -1 %ld %ld %ld %ld 0 0 0 0\n", jump_comparisons.others_on_foot, jump_comparisons.own_on_foot,
		jump_comparisons.others_driving, jump_comparisons.own_driving);
	path(file, directory, house_file("jumps"));
	check(jump_count < JUMP_NOTES && port_link_test_write(file, text, at) == 0, "and who jumped on its screen");
}

#endif
