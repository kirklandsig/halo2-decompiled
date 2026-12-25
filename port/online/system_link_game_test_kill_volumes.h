/* port: the system link game test: the places that kill: beside which
   vehicles they are, and a vehicle moved to the edge of one. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_KILL_VOLUMES_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_KILL_VOLUMES_H

/* ---- the place survey: which of the places the host may
   give stand in a kill volume, for every vehicle as it stands when the
   seat tries begin (all the vehicles) or when the fire lists them (the
   ones its shooters take a seat in). Most maps have no such place, so
   the survey says on which map and beside which vehicle the rule for
   kill volumes can be tested. The host, once a game; it puts nobody. Beside a
   vehicle: the BESIDE_PLACE_COUNT places of the table, on the ground as
   put_beside_vehicle finds it. In front of one: every way out the fire
   tries (FIRE_DISTANCES distances, eight headings, three shifts) that
   has the ground under it, with front_place's places for the players
   the fire puts there ---- */
static bool places_surveyed;
static long survey_beside;	/* places beside a vehicle in a kill volume, in the game's survey */
static long survey_front;	/* ways in front of a vehicle with a place in one */

bool trigger_volume_get_matrix(long trigger_volume_index, transform4x3f *matrix);

/* how far a point is from a trigger volume's box (0 inside it), measured
   in the box's own space as trigger_volume_contains_point brings a point into
   it (the box runs from its matrix's position along its forward, left and up
   for the volume's extents, at 0x30 of its 0x44 bytes); and the box's centre.
   -1 when the volume has no place now (the object it names is gone) */
static real volume_distance(long volume, const real *point, real *centre)
{
	transform4x3f matrix;
	if (!g_scenario || !trigger_volume_get_matrix(volume, &matrix) || matrix.scale == 0.0f)
		return -1.0f;
	const real *extents = (const real *)(*(byte **)((byte *)g_scenario + 0x10c) + volume * 0x44 + 0x30);
	real x = point[0] - matrix.position.x, y = point[1] - matrix.position.y, z = point[2] - matrix.position.z;
	real local[3] =
	{
		(matrix.forward.i * x + matrix.forward.j * y + matrix.forward.k * z) / matrix.scale,
		(matrix.left.i * x + matrix.left.j * y + matrix.left.k * z) / matrix.scale,
		(matrix.up.i * x + matrix.up.j * y + matrix.up.k * z) / matrix.scale
	};
	real outside = 0.0f;
	for (int axis = 0; axis < 3; axis++)
	{
		real over = local[axis] < 0.0f ? -local[axis] : local[axis] > extents[axis] ? local[axis] - extents[axis] : 0.0f;
		outside += over * over;
	}
	centre[0] = matrix.position.x + matrix.scale * 0.5f * (matrix.forward.i * extents[0] + matrix.left.i * extents[1] + matrix.up.i * extents[2]);
	centre[1] = matrix.position.y + matrix.scale * 0.5f * (matrix.forward.j * extents[0] + matrix.left.j * extents[1] + matrix.up.j * extents[2]);
	centre[2] = matrix.position.z + matrix.scale * 0.5f * (matrix.forward.k * extents[0] + matrix.left.k * extents[1] + matrix.up.k * extents[2]);
	return matrix.scale * (real)sqrt((double)outside);
}

/* the map's kill volumes (the list kill_volume_at reads), each with how
   far the nearest of the surveyed vehicles' origins is from its box */
static void survey_kill_volumes(const long *vehicles, long vehicle_count)
{
	if (!g_scenario || !g_kill_volume_globals)
	{
		printf("%sthe place survey: no scenario or no kill volume bits\n", who);
		return;
	}
	byte *scenario = (byte *)g_scenario;
	long count = *(long *)(scenario + 0x230);
	short *volumes = *(short **)(scenario + 0x234);
	long trigger_volumes = *(long *)(scenario + 0x108), on = 0;
	for (long index = 0; volumes && index < count && index < 256; index++)
	{
		short volume = volumes[index];
		if ((g_kill_volume_globals->bits[index >> 5] & (1u << (index & 31))) || volume < 0 || volume >= trigger_volumes)
			continue;
		on++;
		real centre[3] = {0.0f, 0.0f, 0.0f}, nearest = -1.0f;
		long nearest_vehicle = NONE;
		for (long v = 0; v < vehicle_count; v++)
		{
			point3f origin;
			object_get_world_position(vehicles[v], &origin);
			real at[3] = {origin.x, origin.y, origin.z};
			real d = volume_distance(volume, at, centre);
			if (d >= 0.0f && (nearest < 0.0f || d < nearest))
			{
				nearest = d;
				nearest_vehicle = vehicles[v];
			}
		}
		const real *extents = (const real *)(*(byte **)(scenario + 0x10c) + volume * 0x44 + 0x30);
		if (nearest < 0.0f)
			printf("%sthe place survey: kill volume %ld (trigger volume %d) has no place now\n", who, index, volume);
		else
			printf("%sthe place survey: kill volume %ld (trigger volume %d), its box's centre at (%.3f %.3f %.3f), %.1f by %.1f by %.1f: the nearest vehicle 0x%lx is %.2f from it\n",
				who, index, volume, centre[0], centre[1], centre[2], extents[0], extents[1], extents[2],
				(unsigned long)nearest_vehicle, nearest);
	}
	printf("%sthe place survey: %ld kill volumes in the scenario's list, %ld of them on\n", who, count, on);
}

static void survey_places(bool armed, long others)
{
	static const int turns[8] = {0, 1, -1, 2, -2, 3, -3, 4};
	static const real shifts[3] = {0.0f, FIRE_APART, -FIRE_APART};
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles, armed);
	if (!count)
		return;
	places_surveyed = true;
	survey_beside = survey_front = 0;
	long ways_with_ground = 0;
	for (long v = 0; v < count; v++)
	{
		byte *object = object_data(vehicles[v]);
		if (!object)
			continue;
		point3f centre;
		object_get_world_position(vehicles[v], &centre);
		const real *vehicle_forward = (const real *)(object + 0x70);
		char list[BESIDE_PLACE_COUNT * 4 + 1];
		long beside = 0, beside_volume = NONE;
		list[0] = 0;
		for (long n = 0; n < BESIDE_PLACE_COUNT; n++)
		{
			real ground[3];
			beside_place(&centre, vehicle_forward, n, ground);
			long volume = kill_volume_at(ground);
			if (volume == NONE)
				continue;
			sprintf(list + strlen(list), " %ld", n);
			if (beside_volume == NONE)
				beside_volume = volume;
			beside++;
		}
		double heading = atan2((double)vehicle_forward[1], (double)vehicle_forward[0]);
		long ways = 0, front = 0, front_volume = NONE;
		real first_front[3] = {0.0f, 0.0f, 0.0f};
		for (int a = 0; a < FIRE_DISTANCES; a++)
			for (int d = 0; d < 8; d++)
			{
				double angle = heading + (double)turns[d] * 0.7853982;
				real x = (real)cos(angle), y = (real)sin(angle);
				for (int m = 0; m < 3; m++)
				{
					real z = 0.0f;
					if (!ground_at(centre.x + x * FIRE_AHEAD[a] - y * shifts[m], centre.y + y * FIRE_AHEAD[a] + x * shifts[m], centre.z, &z))
						continue;
					ways++;
					for (long t = 0; t < others; t++)
					{
						real place[3];
						front_place(&centre, x, y, FIRE_AHEAD[a], shifts[m], t, others, z, place);
						long volume = kill_volume_at(place);
						if (volume == NONE)
							continue;
						if (front_volume == NONE)
						{
							memcpy(first_front, place, sizeof(first_front));
							front_volume = volume;
						}
						front++;
						break;
					}
				}
			}
		survey_beside += beside;
		survey_front += front;
		ways_with_ground += ways;
		long gunner_seats = 0, seats = vehicle_seats(object, &gunner_seats);
		printf("%sthe place survey: vehicle 0x%lx (%ld seats, %ld of them a gunner's) at (%.3f %.3f %.3f), its up %.2f: %ld of %d places beside it in a kill volume%s%s",
			who, (unsigned long)vehicles[v], seats, gunner_seats, centre.x, centre.y, centre.z, ((const real *)(object + 0x7c))[2],
			beside, (int)BESIDE_PLACE_COUNT,
			beside ? " (the table's" : "", list);
		if (beside)
			printf("; trigger volume %ld)", beside_volume);
		printf("; %ld of %ld ways in front of it with the ground there have a place in one (for %ld players)", front, ways,
			others);
		if (front)
			printf(", the first at (%.3f %.3f %.3f), trigger volume %ld", first_front[0], first_front[1], first_front[2],
				front_volume);
		printf("\n");
	}
	printf("%sthe place survey of %ld %svehicles: %ld places beside them and %ld of %ld ways in front of them in a kill volume\n",
		who, count, armed ? "armed " : "", survey_beside, survey_front, ways_with_ground);
	survey_kill_volumes(vehicles, count);
}

/* ---- the kill volume edge (PORT_TEST_KILL_EDGE 1, with the
   fire, PORT_TEST_ACTIONS 4). Where the maps' vehicles stand, no place beside
   or in front of one is in a kill volume, so in a plain run the place rules
   never have to refuse one for that. With this switch the host moves the fire's
   first vehicle (the first armed one, which the first cycle's shooter is put
   beside) once, at game time KILL_EDGE_TICKS, onto the ground just outside a
   kill volume, its left towards the volume's box, so that the shooter's first
   places beside it (on its left, 0.9 and 1.3 away) and the others' places on
   the forward way's left stand in the volume, and the rules must pass them
   over. The spot: along each upright side of each kill volume's box (every
   KILL_EDGE_STEP, at heights from its top down to its bottom), the nearest to
   the vehicle (a metre up or down counting as KILL_EDGE_CLIMB along the level,
   so that a spot at the vehicle's own height comes first and one on a roof
   last) that is KILL_EDGE_OUT[] outside the side, has ground under it no more
   than KILL_EDGE_DROP below the ground under the vehicle (the box under a whole
   map has its spots at the foot of the cliffs), stands in no kill volume
   itself, has level ground under the vehicle (1.5 ahead and behind along the
   side and 1.2 to its right, within KILL_EDGE_LEVEL of the spot's height and in
   no kill volume: from a slope the vehicle would slide into the volume), and
   puts the first place of the table (on its left, 0.9 away) in this volume.
   When no spot keeps all that, nothing is moved and the check below is not
   made. The game's own call moves it (0xb75a0, as the seat tries move a unit);
   its height above the ground is kept */
#define KILL_EDGE_TICKS 150
#define KILL_EDGE_STEP 2.0f
#define KILL_EDGE_CLIMB 4.0f
#define KILL_EDGE_LEVEL 0.3f
#define KILL_EDGE_DROP 8.0f
static const real KILL_EDGE_OUT[] = {0.6f, 0.5f, 0.7f};
static bool kill_edge_done;
static long kill_edge_vehicle = NONE;	/* the vehicle moved, in this game */

/* the nearest spot found so far */
struct s_kill_edge
{
	real move;	/* how far it is, its climb counted KILL_EDGE_CLIMB times; less than 0 while there is none */
	real spot[3];
	real out[2];	/* the side's outward normal on the level */
	real offset;	/* the one of KILL_EDGE_OUT[] */
	long index;	/* of the volume, in the kill volume list */
	long volume;	/* and in the scenario's trigger volumes */
	long spots;	/* how many were the nearest when they were found */
};

/* whether a vehicle stands level on a spot, its left side towards the box */
static bool kill_edge_is_level(const real *spot, const real *out)
{
	static const real feet[3][2] = {{0.0f, 1.5f}, {0.0f, -1.5f}, {1.2f, 0.0f}};	/* (out, along) */
	for (int f = 0; f < 3; f++)
	{
		real foot[3] =
		{
			spot[0] + out[0] * feet[f][0] - out[1] * feet[f][1],
			spot[1] + out[1] * feet[f][0] + out[0] * feet[f][1],
			0.0f
		};
		if (!ground_at(foot[0], foot[1], spot[2] + 0.5f, &foot[2]) || foot[2] - spot[2] >= KILL_EDGE_LEVEL ||
			spot[2] - foot[2] >= KILL_EDGE_LEVEL || kill_volume_at(foot) != NONE)
			return false;
	}
	return true;
}

/* tries the spots outside one point of a box's side for a vehicle at origin,
   whose origin is height above the ground: true when one of them is nearer
   than the best so far, and is that now */
static bool kill_edge_try(s_kill_edge *best, const real *edge, const real *out, long index, long volume, const point3f *origin, real height)
{
	for (unsigned int k = 0; k < sizeof(KILL_EDGE_OUT) / sizeof(KILL_EDGE_OUT[0]); k++)
	{
		real spot[3] = {edge[0] + out[0] * KILL_EDGE_OUT[k], edge[1] + out[1] * KILL_EDGE_OUT[k], 0.0f};
		if (!ground_at(spot[0], spot[1], edge[2], &spot[2]) || spot[2] < origin->z - height - KILL_EDGE_DROP)
			continue;
		real dx = spot[0] - origin->x, dy = spot[1] - origin->y, dz = spot[2] + height - origin->z;
		real move = (real)sqrt((double)(dx * dx + dy * dy)) + KILL_EDGE_CLIMB * (dz < 0.0f ? -dz : dz);
		if ((best->move >= 0.0f && move >= best->move) || kill_volume_at(spot) != NONE || !kill_edge_is_level(spot, out))
			continue;
		real first[3] = {spot[0] - out[0] * 0.9f, spot[1] - out[1] * 0.9f, spot[2]};
		if (!ground_at(first[0], first[1], spot[2] + height, &first[2]))
			first[2] = spot[2] + height;
		if (kill_volume_at(first) != volume)
			continue;
		best->spots++;
		best->move = move;
		memcpy(best->spot, spot, sizeof(best->spot));
		best->out[0] = out[0];
		best->out[1] = out[1];
		best->offset = KILL_EDGE_OUT[k];
		best->index = index;
		best->volume = volume;
		return true;
	}
	return false;
}

/* looks along one upright side of a kill volume's box: the one across axis a
   (0 the matrix's forward, 1 its left), at 0 or at the box's extent. False
   for a side that lies flat */
static bool kill_edge_side(s_kill_edge *best, const transform4x3f *matrix, const real *extents, int a, bool far_side,
	long index, long volume, const point3f *origin, real height)
{
	const vector3f *across = a ? &matrix->left : &matrix->forward;
	int b = 1 - a;
	real sign = far_side ? 1.0f : -1.0f;
	real out[2] = {sign * across->i, sign * across->j};
	real length = (real)sqrt((double)(out[0] * out[0] + out[1] * out[1]));
	if (length < 0.5f)
		return false;
	out[0] /= length;
	out[1] /= length;
	long steps = (long)(extents[b] / KILL_EDGE_STEP);
	for (long n = 0; n <= steps && n < 512; n++)
	{
		real along = steps ? extents[b] * (real)n / (real)steps : extents[b] * 0.5f;
		for (real up = extents[2]; up > -4.0f; up -= 4.0f)
		{
			real local[3];
			local[a] = far_side ? extents[a] : 0.0f;
			local[b] = along;
			local[2] = up < 0.0f ? 0.0f : up;
			real edge[3] =
			{
				matrix->position.x + matrix->forward.i * local[0] + matrix->left.i * local[1] + matrix->up.i * local[2],
				matrix->position.y + matrix->forward.j * local[0] + matrix->left.j * local[1] + matrix->up.j * local[2],
				matrix->position.z + matrix->forward.k * local[0] + matrix->left.k * local[1] + matrix->up.k * local[2]
			};
			if (kill_edge_try(best, edge, out, index, volume, origin, height))
				break;
		}
	}
	return true;
}

/* the vehicle to the spot, its left (the forward turned a quarter to the
   left) towards the box */
static void kill_edge_put(long vehicle, const s_kill_edge *edge, const point3f *origin, real height, long sides)
{
	point3f place;
	vector3f forward;
	place.x = edge->spot[0];
	place.y = edge->spot[1];
	place.z = edge->spot[2] + height + 0.05f;
	forward.i = -edge->out[1];
	forward.j = edge->out[0];
	forward.k = 0.0f;
	object_detach_by_type(vehicle);
	object_set_position_and_axes(vehicle, &place, &forward, g_real_math_up3d, NULL, false);
	kill_edge_vehicle = vehicle;
	printf("%sthe kill volume edge: vehicle 0x%lx moved from (%.3f %.3f %.3f) to (%.3f %.3f %.3f), %.1f outside a side of kill volume %ld (trigger volume %ld), its left towards it, at game time %ld (%ld sides looked at, %ld spots nearer than the one before)\n",
		who, (unsigned long)vehicle, origin->x, origin->y, origin->z, place.x, place.y, place.z, edge->offset, edge->index,
		edge->volume, g_game_time_globals ? g_game_time_globals->game_time : -1L, sides, edge->spots);
}

static void kill_edge_move(void)
{
	kill_edge_done = true;
	long vehicles[MAXIMUM_VEHICLES];
	if (!g_scenario || !g_kill_volume_globals || !find_vehicles(vehicles, true))
	{
		printf("%sthe kill volume edge: no armed vehicle or no kill volume list; nothing moved\n", who);
		return;
	}
	long vehicle = vehicles[0];
	point3f origin;
	object_get_world_position(vehicle, &origin);
	real below = 0.0f, height = 0.0f;
	if (ground_at(origin.x, origin.y, origin.z, &below))
		height = origin.z - below;
	byte *scenario = (byte *)g_scenario;
	long count = *(long *)(scenario + 0x230);
	short *volumes = *(short **)(scenario + 0x234);
	long trigger_volumes = *(long *)(scenario + 0x108);
	s_kill_edge best;
	memset(&best, 0, sizeof(best));
	best.move = -1.0f;
	best.index = best.volume = NONE;
	long sides = 0;
	for (long index = 0; volumes && index < count && index < 256; index++)
	{
		short volume = volumes[index];
		if ((g_kill_volume_globals->bits[index >> 5] & (1u << (index & 31))) || volume < 0 || volume >= trigger_volumes)
			continue;
		transform4x3f matrix;
		if (!trigger_volume_get_matrix(volume, &matrix) || matrix.scale != 1.0f || matrix.up.k < 0.9f)
			continue;	/* placed on an object, scaled or not upright */
		const real *extents = (const real *)(*(byte **)(scenario + 0x10c) + volume * 0x44 + 0x30);
		for (int side = 0; side < 4; side++)
			sides += kill_edge_side(&best, &matrix, extents, side >> 1, (side & 1) != 0, index, volume, &origin, height);
	}
	if (best.volume == NONE)
		printf("%sthe kill volume edge: no spot found along %ld sides of the kill volumes for vehicle 0x%lx; nothing moved\n",
			who, sides, (unsigned long)vehicle);
	else
		kill_edge_put(vehicle, &best, &origin, height, sides);
}

#endif
