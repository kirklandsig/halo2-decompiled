/* The system link game test checks for kill volumes near vehicles.
   Start at survey_places to see which places the host might give a player
   lie in a kill volume. With PORT_TEST_KILL_EDGE, kill_edge_move tries to
   move a vehicle to the edge of a kill volume so the placement rules have
   a place to refuse.
   Part of system_link_game_test.cpp. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_KILL_VOLUMES_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_KILL_VOLUMES_H

#include "matrix_transform.h"

/* ---- the place survey ----
   The survey finds maps and vehicles where the host can test the rule
   against placing players in kill volumes. Most maps have no kill volume
   near a vehicle.
   The host runs the survey once per game when players first try to get
   seats. It checks all vehicles for the seat test and only the armed
   vehicles available for the vehicle fire test. It moves no players.
   It checks the places beside each vehicle in put_beside_vehicle's table
   and the rows in front that have ground at the center (next_grounded_way). */
static bool places_surveyed;

/* Lengths of the trigger box along its forward, left and up axes. */
static const real *trigger_volume_extents(long volume)
{
	return g_scenario->trigger_volume_entries[volume].extents.n;
}

/* how far a point is from a trigger volume's box, 0 inside it, and the box's
   centre; -1 when the volume has no place now or its scale is zero.
   The matrix position is a corner of the box. */
static real volume_distance(long volume, const real *point, real *centre)
{
	transform4x3f matrix;
	if (!g_scenario || !trigger_volume_get_matrix(volume, &matrix) || matrix.scale == 0.0f)
		return -1.0f;
	const real *extents = trigger_volume_extents(volume);
	vector3f offset = {{point[0] - matrix.position.x, point[1] - matrix.position.y, point[2] - matrix.position.z}};
	real local[3] =
	{
		dot3f(&matrix.forward, &offset) / matrix.scale,
		dot3f(&matrix.left, &offset) / matrix.scale,
		dot3f(&matrix.up, &offset) / matrix.scale
	};
	real outside = 0.0f;
	for (int axis = 0; axis < 3; axis++)
	{
		real over = local[axis] < 0.0f ? -local[axis] : local[axis] > extents[axis] ? local[axis] - extents[axis] : 0.0f;
		outside += over * over;
	}
	/* Rotate the full diagonal before scaling it to keep the reported centre's rounding. */
	vector3f diagonal = {{extents[0], extents[1], extents[2]}};
	matrix_transform_vector(&matrix, &diagonal, &diagonal);
	centre[0] = matrix.position.x + matrix.scale * 0.5f * diagonal.i;
	centre[1] = matrix.position.y + matrix.scale * 0.5f * diagonal.j;
	centre[2] = matrix.position.z + matrix.scale * 0.5f * diagonal.k;
	return matrix.scale * (real)sqrt((double)outside);
}

/* says of each kill volume that is on where it is, and how far the nearest of
   the vehicles is from it */
static void survey_kill_volumes(const long *vehicles, long vehicle_count)
{
	if (!g_scenario || !g_kill_volume_globals)
	{
		printf("%sthe place survey: no scenario or no kill volume bits\n", who);
		return;
	}
	s_kill_volume_list list = kill_volume_list();
	long on = 0;
	long index = NONE;
	short volume;
	while (next_active_kill_volume(list, index, volume))
	{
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
		const real *extents = trigger_volume_extents(volume);
		if (nearest < 0.0f)
			printf("%sthe place survey: kill volume %ld (trigger volume %d) has no place now\n", who, index, volume);
		else
			printf("%sthe place survey: kill volume %ld (trigger volume %d), its box's centre at (%.3f %.3f %.3f), %.1f by %.1f by %.1f: the nearest vehicle 0x%lx is %.2f from it\n",
				who, index, volume, centre[0], centre[1], centre[2], extents[0], extents[1], extents[2],
				(unsigned long)nearest_vehicle, nearest);
	}
	printf("%sthe place survey: %ld kill volumes in the scenario's list, %ld of them on\n", who, list.count, on);
}

/* What the survey finds for one vehicle, either at the places beside it or on the
   ways in front of it. killing counts the places that lie in a kill volume, or
   the ways that have such a place. */
struct s_survey
{
	long tried;		/* all places beside, or ways in front that have ground */
	long killing;
	long volume;		/* the first one's, or NONE */
	real first[3];
};

static void survey_note(s_survey *survey, const real *place, long volume)
{
	if (!survey->killing++)
	{
		survey->volume = volume;
		memcpy(survey->first, place, sizeof(survey->first));
	}
}

/* Counts the places beside the vehicle that lie in a kill volume.
   Records the first such place in survey and lists all their table
   numbers in list. */
static void survey_beside_vehicle(const point3f *centre, const real *vehicle_forward, s_survey *survey, char *list)
{
	memset(survey, 0, sizeof(*survey));
	survey->volume = NONE;
	list[0] = 0;
	for (long n = 0; n < BESIDE_PLACE_COUNT; n++)
	{
		real ground[3];
		beside_place(centre, vehicle_forward, n, ground);
		long volume = kill_volume_at(ground);
		survey->tried++;
		if (volume == NONE)
			continue;
		sprintf(list + strlen(list), " %ld", n);
		survey_note(survey, ground, volume);
	}
}

/* Counts a row once if any of its players would stand in a kill volume. */
static void survey_way(const point3f *centre, const s_way_out *way, long others, s_survey *survey)
{
	survey->tried++;
	for (long t = 0; t < others; t++)
	{
		real place[3];
		ground_on_way(centre, way, place_across(others, way->shift, t), place);
		long volume = kill_volume_at(place);
		if (volume != NONE)
		{
			survey_note(survey, place, volume);
			return;
		}
	}
}

static void survey_front_of_vehicle(const point3f *centre, const real *vehicle_forward, long others, s_survey *survey)
{
	double heading = atan2((double)vehicle_forward[1], (double)vehicle_forward[0]);
	memset(survey, 0, sizeof(*survey));
	survey->volume = NONE;
	s_way_search search = {};
	while (next_grounded_way(centre, heading, &search))
		survey_way(centre, &search.way, others, survey);
}

/* Reports which places beside and in front of vehicles lie in kill volumes.
   If armed is true, the survey uses the vehicles available for vehicle fire.
   Otherwise it uses all vehicles. others is the number of players to put
   in front of each vehicle. The survey counts as complete only if it finds
   at least one vehicle. */
static void survey_places(bool armed, long others)
{
	long vehicles[MAXIMUM_VEHICLES];
	long count = find_vehicles(vehicles, armed);
	if (!count)
		return;
	places_surveyed = true;
	long beside_in_all = 0, front_in_all = 0, ways_in_all = 0;
	for (long v = 0; v < count; v++)
	{
		const s_unit_record *object = unit_data(vehicles[v]);
		if (!object)
			continue;
		point3f centre;
		s_survey beside, front;
		char list[BESIDE_PLACE_COUNT * 4 + 1];	/* " 23" and the like for each */
		const real *vehicle_forward = &object->forward.i;
		object_get_world_position(vehicles[v], &centre);
		survey_beside_vehicle(&centre, vehicle_forward, &beside, list);
		survey_front_of_vehicle(&centre, vehicle_forward, others, &front);
		beside_in_all += beside.killing;
		front_in_all += front.killing;
		ways_in_all += front.tried;

		/* the vehicle's line */
		long gunner_seats = 0, seats = vehicle_seats((const byte *)object, &gunner_seats);
		printf("%sthe place survey: vehicle 0x%lx (%ld seats, %ld of them a gunner's) at (%.3f %.3f %.3f), its up %.2f: %ld of %ld places "
			"beside it in a kill volume%s%s", who, (unsigned long)vehicles[v], seats, gunner_seats, centre.x, centre.y, centre.z,
			object->up.k, beside.killing, beside.tried, beside.killing ? " (the table's" : "", list);
		if (beside.killing)
			printf("; trigger volume %ld)", beside.volume);
		printf("; %ld of %ld ways in front of it with the ground there have a place in one (for %ld players)", front.killing, front.tried,
			others);
		if (front.killing)
			printf(", the first at (%.3f %.3f %.3f), trigger volume %ld", front.first[0], front.first[1], front.first[2], front.volume);
		printf("\n");
	}
	printf("%sthe place survey of %ld %svehicles: %ld places beside them and %ld of %ld ways in front of them in a kill volume\n",
		who, count, armed ? "armed " : "", beside_in_all, front_in_all, ways_in_all);
	survey_kill_volumes(vehicles, count);
}

/* ---- the kill volume edge (PORT_TEST_KILL_EDGE 1, with the vehicle fire) ----
   Where the maps' vehicles stand, no place beside or in front of one lies in a
   kill volume, so a plain run never asks the place rules to refuse one for that.
   With this switch the host moves a vehicle, before the first cycle, to the
   ground just outside a kill volume, its left towards it. The vehicle is the
   first armed one, beside which the first shooter is put. The first place on
   its left lies in the volume. In runs longer than 40 seconds, the rules must
   refuse at least one place beside a vehicle or in front of one (check_host_fire).

   The search follows each side of every active, upright, unscaled box.
   It samples points about KILL_EDGE_STEP apart along the side. At each
   point it works down from the top of the box and tries the distances
   outside the box in KILL_EDGE_OUT order. As soon as a spot improves on
   the best so far, the search moves on to the next point along the side.
   A change in height counts KILL_EDGE_CLIMB times as much as the same
   distance on level ground. The search keeps a nearer spot only if it
   - has ground, no more than KILL_EDGE_DROP below the vehicle's own (the box
     under a whole map has its spots at the foot of the cliffs);
   - is in no kill volume, and is level: from a slope the vehicle would slide
     into the volume (kill_edge_is_level);
   - has the first place on the vehicle's left in this volume.
   With no such spot nothing is moved, and nothing is checked */
#define KILL_EDGE_TICKS 150		/* the game time from which the vehicle may be moved */
#define KILL_EDGE_STEP 2.0f
#define KILL_EDGE_MAX_SIDE_SAMPLES 512
#define KILL_EDGE_VERTICAL_STEP 4.0f
#define KILL_EDGE_CLIMB 4.0f	/* a unit up or down counts as so many along, favoring spots at the vehicle's height */
#define KILL_EDGE_LEVEL 0.3f	/* the ground around a level spot is this near its height */
#define KILL_EDGE_DROP 8.0f
static const real KILL_EDGE_OUT[] = {0.6f, 0.5f, 0.7f};
static bool kill_edge_done;		/* it has been tried in this game */
static long kill_edge_vehicle = NONE;	/* the vehicle that was moved */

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

/* whether a vehicle stands level on a spot, its left side towards the box: the
   ground ahead of it, behind it and on its right is as high, and outside the
   kill volumes */
static bool kill_edge_is_level(const real *spot, const real *out)
{
	static const real feet[3][2] = {{0.0f, 1.5f}, {0.0f, -1.5f}, {1.2f, 0.0f}};	/* how far out from the box, and along it */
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

/* Tries spots outside the box at edge, in the direction out.
   The vehicle's origin is at origin, height above the ground.
   The first suitable spot that improves on best replaces it.
   Returns true if best changes. */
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
		/* Left points straight into the box. Using the outward normal
		   directly avoids rounding a turn through an angle at the boundary. */
		real distance = BESIDE_PLACES[0].distance;
		real first[3] = {spot[0] - out[0] * distance, spot[1] - out[1] * distance, 0.0f};
		first[2] = ground_or_height(first[0], first[1], spot[2] + height);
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

/* Searches one side of a kill volume's box for a nearer spot for the vehicle
   with the first place on its left inside the volume. Returns true if it
   searches the side, even if it finds no better spot. Returns false if the
   horizontal part of the axis pointing out of the box has length below 0.5.
   The axis can be too short or point too steeply up or down. */
static bool kill_edge_side(s_kill_edge *best, const transform4x3f *matrix, const real *extents, int axis, bool far_side,
	long index, long volume, const point3f *origin, real height)
{
	const vector3f *across = axis ? &matrix->left : &matrix->forward;
	int other_axis = 1 - axis;
	real sign = far_side ? 1.0f : -1.0f;
	real out[2] = {sign * across->i, sign * across->j};
	real length = (real)sqrt((double)(out[0] * out[0] + out[1] * out[1]));
	/* The game copies forward and up without normalizing them and computes
	   left from their cross product. Attached boxes also use the node transform. */
	if (length < 0.5f)
		return false;
	out[0] /= length;
	out[1] /= length;
	long steps = (long)(extents[other_axis] / KILL_EDGE_STEP);
	for (long n = 0; n <= steps && n < KILL_EDGE_MAX_SIDE_SAMPLES; n++)
	{
		real along = steps ? extents[other_axis] * (real)n / (real)steps : extents[other_axis] * 0.5f;
		real local[3];
		local[axis] = far_side ? extents[axis] : 0.0f;
		local[other_axis] = along;
		/* Clamp a partial last step to the foot. A full step below
		   the box ends the search without another probe. */
		for (real up = extents[2]; up > -KILL_EDGE_VERTICAL_STEP; up -= KILL_EDGE_VERTICAL_STEP)
		{
			local[2] = up < 0.0f ? 0.0f : up;
			/* Add the corner first. matrix_transform_point adds it last,
			   which can move a probe across the edge. */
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

/* moves the vehicle to the spot, its left towards the box and 0.05 higher above
   the ground than it was; sides: how many sides were looked along */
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
	put_upright(vehicle, place, forward);
	kill_edge_vehicle = vehicle;
	printf("%sthe kill volume edge: vehicle 0x%lx moved from (%.3f %.3f %.3f) to (%.3f %.3f %.3f), %.1f outside a side of kill volume %ld (trigger volume %ld), its left towards it, at game time %ld (%ld sides looked at, %ld spots nearer than the one before)\n",
		who, (unsigned long)vehicle, origin->x, origin->y, origin->z, place.x, place.y, place.z, edge->offset, edge->index,
		edge->volume, game_ticks(), sides, edge->spots);
}

/* the host, once a game: finds the spot and moves the vehicle there */
static void kill_edge_move(void)
{
	kill_edge_done = true;

	/* the vehicle, and how high it stands above the ground */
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

	/* the nearest spot beside any kill volume */
	s_kill_volume_list list = kill_volume_list();
	s_kill_edge best;
	memset(&best, 0, sizeof(best));
	best.move = -1.0f;
	best.index = best.volume = NONE;
	long sides = 0;
	long index = NONE;
	short volume;
	while (next_active_kill_volume(list, index, volume))
	{
		transform4x3f matrix;
		if (!trigger_volume_get_matrix(volume, &matrix) || matrix.scale != 1.0f || matrix.up.k < 0.9f)
			continue;	/* no matrix, scaled or not upright */
		const real *extents = trigger_volume_extents(volume);
		for (int axis = 0; axis < 2; axis++)
			for (int far_side = 0; far_side < 2; far_side++)
				sides += kill_edge_side(&best, &matrix, extents, axis, far_side != 0, index, volume, &origin, height);
	}
	if (best.volume == NONE)
		printf("%sthe kill volume edge: no spot found along %ld sides of the kill volumes for vehicle 0x%lx; nothing moved\n",
			who, sides, (unsigned long)vehicle);
	else
		kill_edge_put(vehicle, &best, &origin, height, sides);
}

#endif
