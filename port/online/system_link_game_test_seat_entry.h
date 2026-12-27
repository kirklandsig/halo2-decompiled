/* port: The system link game test checks whether a player can enter a
   vehicle from a given place. Start at seat_test_at_place for the host's
   prediction before it moves the player. Then see seat_check_frame for
   what each copy records when its player tries to enter.
   full_house_test.cpp includes this file too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_SEAT_ENTRY_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_SEAT_ENTRY_H

#include "units.h"
#include "player_interaction.h"

/* ---- the game's own rule for a seat ----
   X takes what the game's search offers the player in that tick
   (player_find_interaction_target 0x151110). Of a vehicle that is its best seat
   (unit_find_best_seat 0xc8bb0), and a seat counts only when all of this holds:
   1. It is open to such a unit (seat_offered_to).
   2. One of its entry markers, four at most, is in reach
      (vehicle_seat_is_in_reach 0xc6fb0). For that the marker must be near enough
      to the player's eyes, the player must look towards it, the marker must face
      the player, and the two must move at about the same speed
      (vehicle_seat_accepts_approach 0xc9040; how much of each is allowed is in
      the seat's definition).
   3. The unit has an animation for getting in.
   4. The vehicle takes it (vehicle_seat_can_take_unit 0xc92c0). The seat is
      free, and no weapon in the unit's hands rules it out. A boarding seat,
      from which one throws a rider out, needs an enemy in the seat it leads to.
      A player also needs a clear line from its middle to the vehicle's.

   The host predicts whether a place allows entry into an empty vehicle
   (seat_test_at_place). It assumes the player stands there at rest and
   faces the way its copy will turn it. It skips the animation and relative
   speed tests. The markers alone would not do. A low
   vehicle that nobody rides has one seat open, the driver's, whose marker
   reaches 1.25; those of its boarding seats reach 1.5 to 3, and only the last
   rule refuses them. Nor would a rule of distances: between two vehicles side by
   side a player turns to the nearer one, and gets no seat. */
bool __stdcall vehicle_seat_is_in_reach(long vehicle_index, long rider_index, short seat_index);
bool __stdcall vehicle_seat_can_take_unit(long unit_index, long vehicle_index, short seat_index, long *blocker_index, bool *is_boarding_seat);
void unit_get_eye_position(long unit_index, point3f *position);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
point3f *object_get_center_of_mass(long object_index, point3f *result);
bool weapon_prevents_driver_seat(long weapon_index);
bool weapon_prevents_gunner_seat(long weapon_index);

static const long SEAT_LINE_RAY = 0x80080d;	/* vehicle_seat_can_take_unit's flags for a player's line to the vehicle */

enum { SEAT_ENTRY_MARKERS = 4 };	/* as many as vehicle_seat_is_in_reach looks at */

/* bits of a seat's flags, as unit_object_type.cpp reads them */
enum
{
	SEAT_DRIVES_BIT = 2,
	SEAT_FIRES_BIT = 3,
	SEAT_NEEDS_DRIVER_BIT = 9,	/* open only once somebody drives */
	SEAT_BOARDS_BIT = 11,		/* leads to another seat, whose rider it throws out */
	SEAT_NEEDS_ENEMY_BIT = 14,	/* open only with an enemy aboard */
	SEAT_NO_PLAYER_BIT = 16,
	SEAT_PLAYERS_ONLY_BIT = 17
};

/* a seat's definition in the vehicle's tag (an s_unit_seat_definition), or NULL */
static const byte *seat_definition(const byte *object, long seat)
{
	long definition_index = *(const long *)object;
	const byte *definition = g_tag_instances && definition_index != NONE ? g_tag_instances[definition_index & 0xffff].bytes : NULL;
	if (!definition || seat < 0 || seat >= *(const long *)(definition + 0x1c8))
		return NULL;
	const byte *seats = *(byte *const *)(definition + 0x1cc);
	return seats ? seats + seat * sizeof(s_unit_seat_definition) : NULL;
}

/* the first rule: whether the seat is open to such a unit at all */
static bool seat_offered_to(const byte *vehicle_object, const byte *seat, const byte *unit_object)
{
	const s_unit_record *vehicle = (const s_unit_record *)vehicle_object, *unit = (const s_unit_record *)unit_object;
	dword flags = ((const s_unit_seat_definition *)seat)->flag_bits;
	bool player = unit->controlling_player != NONE;
	if (player && ((vehicle->state_flags >> _unit_block_player_entry_bit) & 1))
		return false;
	if (player ? ((flags >> SEAT_NO_PLAYER_BIT) & 1) : ((flags >> SEAT_PLAYERS_ONLY_BIT) & 1))
		return false;
	if (((flags >> SEAT_NEEDS_DRIVER_BIT) & 1) && vehicle->driver_index == NONE)
		return false;
	return true;
}

/* Returns true if the boarding rules and the weapons in both hands allow
   the unit to enter this seat in an empty vehicle. It follows
   vehicle_seat_can_take_unit (0xc92c0) with no riders aboard.
   seat_test_at_place checks the clear line to the vehicle separately. */
static bool seat_open_when_empty(const byte *seat, const byte *unit_object)
{
	const s_unit_record *unit = (const s_unit_record *)unit_object;
	dword flags = ((const s_unit_seat_definition *)seat)->flag_bits;
	if ((flags >> SEAT_BOARDS_BIT) & 1)
	{
		if (((const s_unit_seat_definition *)seat)->boarding_target_seat != NONE || ((flags >> SEAT_NEEDS_ENEMY_BIT) & 1))
			return false;
	}
	for (long hand = 0; hand < 2; hand++)
	{
		long slot = unit->weapon_slots[hand];
		long weapon = slot >= 0 && slot < 4 ? unit->weapon_object_indices[slot] : NONE;
		if (weapon != NONE && ((((flags >> SEAT_DRIVES_BIT) & 1) && weapon_prevents_driver_seat(weapon)) ||
			(((flags >> SEAT_FIRES_BIT) & 1) && weapon_prevents_gunner_seat(weapon))))
			return false;
	}
	return true;
}

/* one entry marker against the second rule's three tests of the place, each
   with what the seat's definition allows */
struct s_seat_marker_test
{
	long seat;			/* NONE: no marker looked at */
	real distance, reach;		/* from the eyes */
	real facing, facing_limit;	/* the angle between the facing and the way to the marker */
	real cone, cone_limit;		/* the angle between the marker's facing and the way back to the eyes */
	int failed;			/* how many of the three fail */
	real excess;			/* by how much, added up */
};

/* the angle between two unit vectors, as unit_vector3f_angle_between 0x11cf50 */
static real vector_angle(const real *a, const real *b)
{
	if (a[0] == b[0] && a[1] == b[1] && a[2] == b[2])
		return 0.0f;
	real d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
	d = d < -1.0f ? -1.0f : d > 1.0f ? 1.0f : d;
	return (real)acos((double)d);
}

/* fills in the test of one marker, for eyes at a point and a facing */
static void seat_marker_test(const byte *seat, long seat_index, const s_object_marker *marker, const real *eye,
	const real *facing, s_seat_marker_test *test)
{
	const s_unit_seat_definition *limits = (const s_unit_seat_definition *)seat;
	real way[3] = {marker->matrix.position.x - eye[0], marker->matrix.position.y - eye[1], marker->matrix.position.z - eye[2]};
	real length = (real)sqrt((double)(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]));
	if (!(fabs(length) < 0.0001f))
	{
		real scale = 1.0f / length;
		way[0] *= scale;
		way[1] *= scale;
		way[2] *= scale;
	}
	else
		length = 0.0f;
	const real forward[3] = {marker->matrix.forward.i, marker->matrix.forward.j, marker->matrix.forward.k};
	test->seat = seat_index;
	test->distance = length;
	test->reach = limits->entry_distance;
	test->facing = vector_angle(facing, way);
	test->facing_limit = limits->maximum_aim_angle;
	test->cone = 3.1415927f - vector_angle(forward, way);
	test->cone_limit = limits->maximum_approach_angle;
	test->failed = 0;
	test->excess = 0.0f;
	/* written the game's way round, so that no number at all fails too */
	if (!(test->reach > test->distance))
	{
		test->failed++;
		test->excess += test->distance - test->reach;
	}
	if (!(test->facing_limit >= test->facing))
	{
		test->failed++;
		test->excess += test->facing - test->facing_limit;
	}
	if (!(test->cone_limit >= test->cone))
	{
		test->failed++;
		test->excess += test->cone - test->cone_limit;
	}
}

/* whether an entry marker of one of the vehicle's seats passes, for eyes at a
   point and a facing: of the seats that the unit may have, or with open_only of
   those that are open while nobody rides the vehicle. best gets that marker's
   test, or that of the one nearest to passing */
static bool seat_markers_test(long vehicle, const byte *unit_object, const real *eye, const real *facing,
	s_seat_marker_test *best, bool open_only = false)
{
	byte *object = object_data(vehicle);
	bool passes = false;
	memset(best, 0, sizeof(*best));
	best->seat = NONE;
	best->failed = 4;
	if (!object || !unit_object)
		return false;
	long count = vehicle_seats(object);
	for (long s = 0; s < count && !passes; s++)
	{
		const byte *seat = seat_definition(object, s);
		if (!seat || !seat_offered_to(object, seat, unit_object) || (open_only && !seat_open_when_empty(seat, unit_object)))
			continue;
		s_object_marker markers[SEAT_ENTRY_MARKERS];
		short found = object_find_markers(vehicle, ((const s_unit_seat_definition *)seat)->entry_marker_name, markers,
			SEAT_ENTRY_MARKERS, false);
		for (short m = 0; m < found && !passes; m++)
		{
			s_seat_marker_test test;
			seat_marker_test(seat, s, &markers[m], eye, facing, &test);
			if (test.failed < best->failed || (test.failed == best->failed && test.excess < best->excess))
				*best = test;
			passes = test.failed == 0;
		}
	}
	return passes;
}

/* a marker's test in words; how many letters they are, 512 at most */
static int seat_marker_text(char *text, const s_seat_marker_test *test)
{
	if (test->seat == NONE)
		return sprintf(text, "no entry marker of a seat it may have");
	return sprintf(text, "the nearest entry marker to passing is seat %ld's: %.2f from the eye (reach %.2f), facing off %.2f (limit %.2f), its cone %.2f (limit %.2f)",
		test->seat, test->distance, test->reach, test->facing, test->facing_limit, test->cone, test->cone_limit);
}

/* How high above the ground a standing player has its eyes, and its middle, from
   which its line to the vehicle goes. 0 until it was measured */
static real seat_eye_height;
static real seat_line_height;
static long seat_eye_measures;

/* measures them on the players themselves: on every one that is on foot, does
   not crouch and does not fall. The last measure stays */
static void measure_eye_height(void)
{
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long parent = NONE;
		long unit_index = player_unit(i, &parent);
		byte *unit = object_data(unit_index);
		real position[3], ground_z = 0.0f;
		if (unit_index == NONE || parent != NONE || !unit || !player_unit_position(i, position))
			continue;
		vector3f velocity;
		object_root_read_velocities(unit_index, &velocity, NULL);
		if (((const s_unit_record *)unit)->crouch != 0.0f || fabs(velocity.k) > 0.05f)
			continue;
		point3f from;
		vector3f down;
		from.x = position[0];
		from.y = position[1];
		from.z = position[2] + 1.0f;
		down.i = 0.0f;
		down.j = 0.0f;
		down.k = -5.0f;
		if (!collision_ray(FOOTSTEP_RAY, &from, &down, unit_index, NONE, &ground_z))
			continue;
		point3f eye, line;
		unit_get_eye_position(unit_index, &eye);
		object_get_center_of_mass(unit_index, &line);
		real height = eye.z - ground_z, line_height = line.z - ground_z;
		if (height > 0.2f && height < 2.0f && line_height > 0.0f && line_height < 2.0f)
		{
			if (!seat_eye_measures)
				printf("%sthe seat-entry test: a standing player's eye is %.3f above the ground under it, its line's point %.3f (%.3f across from its position; player %ld)\n",
					who, height, line_height, (real)sqrt((double)((line.x - position[0]) * (line.x - position[0]) +
					(line.y - position[1]) * (line.y - position[1]))), i);
			seat_eye_height = height;
			seat_line_height = line_height;
			seat_eye_measures++;
		}
	}
}

/* whether the game would offer the player a seat of the vehicle from a place on
   the ground (the rules above); why, of 512 letters, gets the reason when not.
   With no measure of the eyes yet it says yes */
static bool seat_test_at_place(long vehicle, long unit_index, const real *ground, char *why, size_t why_size)
{
	byte *unit = object_data(unit_index);
	if (!unit || seat_eye_height <= 0.0f)
	{
		sprintf(why, "the eye's height is not measured yet: not judged");
		return true;
	}

	/* its copy will turn it to the nearest vehicle a try may use (face_seat_vehicle) */
	long vehicles[MAXIMUM_VEHICLES];
	long count = seat_vehicles(vehicles), faced = NONE;
	real nearest = SEAT_NEAR, facing[3] = {0.0f, 0.0f, 0.0f};
	for (long k = 0; k < count; k++)
	{
		point3f centre;
		object_get_world_position(vehicles[k], &centre);
		real dx = centre.x - ground[0], dy = centre.y - ground[1];
		real d = (real)sqrt((double)(dx * dx + dy * dy));
		if (d < nearest && d > 0.01f)
		{
			nearest = d;
			facing[0] = dx / d;
			facing[1] = dy / d;
			faced = vehicles[k];
		}
	}
	if (faced == NONE)
	{
		sprintf(why, "no vehicle a try may use within %.0f there: its copy would not ask", SEAT_NEAR);
		return false;
	}

	/* a marker in reach, of a seat that is open */
	const real eye[3] = {ground[0], ground[1], ground[2] + seat_eye_height};
	s_seat_marker_test best;
	if (!seat_markers_test(vehicle, unit, eye, facing, &best, true))
	{
		int n = faced == vehicle ? sprintf(why, "facing it, of the seats open while nobody rides it ") :
			sprintf(why, "facing vehicle 0x%lx, %.2f away, of the seats open while nobody rides it ", (unsigned long)faced, nearest);
		if (n > 0 && (size_t)n < why_size)
			seat_marker_text(why + n, &best);
		return false;
	}

	/* and a clear line to the vehicle. The game gives its ray's result no
	   material before it asks, and so does this */
	point3f from, to;
	vector3f along;
	from.x = ground[0];
	from.y = ground[1];
	from.z = ground[2] + seat_line_height;
	object_get_center_of_mass(vehicle, &to);
	along.i = to.x - from.x;
	along.j = to.y - from.y;
	along.k = to.z - from.z;
	union
	{
		byte bytes[0x100];
		struct { long type; real t; real point[3]; byte unknown14[0x24 - 0x14]; short material; } hit;
	} result;
	memset(&result, 0, sizeof(result));
	result.hit.material = NONE;
	if (collision_trace_line(SEAT_LINE_RAY, &from, &along, unit_index, vehicle, (s_collision_test_result *)&result))
	{
		sprintf(why, "seat %ld's marker passes, but the line from there to the vehicle hits something (kind %ld) %.2f of the way",
			best.seat, result.hit.type, result.hit.t);
		return false;
	}
	return true;
}

/* ---- the game's verdict on a try ----
   Each copy asks the game, in each frame in which its own player holds X at a
   vehicle, whether it lets the player into a seat, and holds this file's test of
   the markers beside it. So a try that ends with no seat can be told from one
   whose place was a bad one. The try under way: */
static long check_try = NONE;
static long check_vehicle = NONE;
static long check_frames;	/* its frames with X held at a vehicle, and of them those in which */
static long check_offered;	/* - the game's search offered a seat */
static long check_markers;	/* - a marker of a seat was in reach (vehicle_seat_is_in_reach) */
static long check_refused;	/* - but the vehicle took the player into none of those seats (vehicle_seat_can_take_unit) */
static long check_enterable;	/* - it took the player into some seat */
static long check_open;		/* - this file's test passed for a seat that is open while nobody rides the vehicle */
static long check_differs;	/* - this file's test and vehicle_seat_is_in_reach disagreed */
static bool check_sat;		/* the player got its seat */
/* and its last such frame: what the search offered, and the player's eyes and facing */
static short check_priority;
static short check_seat;
static long check_object = NONE;
static real check_eye[3];
static real check_facing[3];
static s_seat_marker_test check_nearest;
static s_seat_marker_test check_open_nearest;
static real check_max_relative_speed;	/* the most that the unit's and the vehicle's speeds were apart */
/* and in this game: */
static long checks_printed_sat;	/* the tries with a seat that were told of; three are, to compare */
static long game_refused_tries;	/* the tries with no seat in which the game let the player into none in any frame */
static long game_enterable_tries;	/* and those in which it did in some frame */

/* the try is over: a line on it, and it is counted */
static void seat_check_end(void)
{
	if (check_try != NONE && check_frames > 0 && (!check_sat || checks_printed_sat < 3))
	{
		char nearest[512];
		seat_marker_text(nearest, &check_open_nearest);
		printf("%sseat try %ld at vehicle 0x%lx: %s; X held in %ld frames, the game's own search offered a seat in %ld (the last: priority %d, object 0x%lx, seat %d), its marker test held in %ld, its leave refused in %ld, both let the player into a seat in %ld; this file's place test disagreed with the marker test in %ld, passed for a seat open with no rider in %ld; at the last: the eye at (%.3f %.3f %.3f), facing (%.2f %.2f %.2f), of the seats open with no rider %s; speeds apart %.2f at most\n",
			who, check_try, (unsigned long)check_vehicle, check_sat ? "it got a seat" : "no seat", check_frames, check_offered,
			check_priority, (unsigned long)check_object, check_seat, check_markers, check_refused, check_enterable, check_differs,
			check_open, check_eye[0], check_eye[1], check_eye[2], check_facing[0], check_facing[1], check_facing[2], nearest,
			check_max_relative_speed);
		if (check_sat)
			checks_printed_sat++;
	}
	if (check_try != NONE && check_frames > 0 && !check_sat)
	{
		if (check_enterable)
			game_enterable_tries++;
		else
			game_refused_tries++;
	}
	check_try = NONE;
	check_vehicle = check_object = NONE;
	check_frames = check_offered = check_markers = check_refused = check_differs = check_enterable = check_open = 0;
	check_sat = false;
	check_priority = 0;
	check_seat = NONE;
	check_max_relative_speed = 0.0f;
}

/* a frame of a try. holding: the player holds X at that vehicle, and has no seat;
   seated: it has one */
static void seat_check_frame(long own, long this_try, bool holding, long vehicle, bool seated)
{
	if (this_try != check_try)
	{
		seat_check_end();
		check_try = this_try;
	}
	if (seated)
		check_sat = true;
	long unit_index = holding ? player_unit(own, NULL) : NONE;
	byte *unit = object_data(unit_index), *object = object_data(vehicle);
	if (!unit || !object)
		return;
	check_frames++;
	check_vehicle = vehicle;

	/* what the game's search offers: an s_player_action_target, which begins
	   with the thing to take */
	byte offer[16];
	memset(offer, 0, sizeof(offer));
	player_find_interaction_target(own, offer);
	check_priority = ((const s_target_candidate *)offer)->priority;
	check_seat = ((const s_target_candidate *)offer)->seat_index;
	check_object = ((const s_target_candidate *)offer)->object_index;
	if (check_priority >= _interaction_friendly_occupied_seat && check_priority <= _interaction_boarding_seat)
		check_offered++;

	/* this file's test of the markers */
	point3f eye;
	unit_get_eye_position(unit_index, &eye);
	check_eye[0] = eye.x;
	check_eye[1] = eye.y;
	check_eye[2] = eye.z;
	memcpy(check_facing, &((const s_unit_record *)unit)->aim_direction, sizeof(check_facing));
	bool place = seat_markers_test(vehicle, unit, check_eye, check_facing, &check_nearest);
	if (seat_markers_test(vehicle, unit, check_eye, check_facing, &check_open_nearest, true))
		check_open++;

	/* and the game's own two, for each seat the player may have */
	bool markers = false, leave = false;
	long count = vehicle_seats(object);
	for (long s = 0; s < count; s++)
	{
		const byte *seat = seat_definition(object, s);
		if (!seat || !seat_offered_to(object, seat, unit) || !vehicle_seat_is_in_reach(vehicle, unit_index, (short)s))
			continue;
		markers = true;
		long blocker = NONE;
		bool boarding = false;
		if (vehicle_seat_can_take_unit(unit_index, vehicle, (short)s, &blocker, &boarding))
			leave = true;
	}
	if (markers)
		check_markers++;
	if (markers && !leave)
		check_refused++;
	if (leave)
		check_enterable++;

	/* Compare the two marker tests. Only the game checks relative speed.
	   If only this file's test passes, count the disagreement only when
	   the player's speed relative to the vehicle is below 0.05.
	   If only the game's test passes, always count the disagreement. */
	vector3f unit_velocity, vehicle_velocity;
	object_root_read_velocities(unit_index, &unit_velocity, NULL);
	object_root_read_velocities(vehicle, &vehicle_velocity, NULL);
	real dx = unit_velocity.i - vehicle_velocity.i, dy = unit_velocity.j - vehicle_velocity.j,
		dz = unit_velocity.k - vehicle_velocity.k;
	real relative_speed = (real)sqrt((double)(dx * dx + dy * dy + dz * dz));
	if (relative_speed > check_max_relative_speed)
		check_max_relative_speed = relative_speed;
	if ((markers && !place) || (place && !markers && relative_speed < 0.05f))
		check_differs++;
}

/* the host, once a game: a line for each seat of each low vehicle, with what its
   definition allows and where its entry markers are and face, as forward, left
   and up from the vehicle's origin */
static void seat_entries_report(void)
{
	real lowest = lowest_first_place();
	for (long k = 0; k < first_count; k++)
	{
		long vehicle = first_vehicles[k];
		byte *object = object_data(vehicle);
		if (!object || first_places[k][2] > lowest + SEAT_RAISED)
			continue;
		const real *forward = (const real *)&((const s_object_common_datum *)object)->forward;
		const real *up = (const real *)&((const s_object_common_datum *)object)->up;
		const real left[3] = {up[1] * forward[2] - up[2] * forward[1], up[2] * forward[0] - up[0] * forward[2],
			up[0] * forward[1] - up[1] * forward[0]};
		point3f centre;
		object_get_world_position(vehicle, &centre);
		long count = vehicle_seats(object);
		for (long s = 0; s < count; s++)
		{
			const s_unit_seat_definition *seat = (const s_unit_seat_definition *)seat_definition(object, s);
			if (!seat)
				continue;
			s_object_marker markers[SEAT_ENTRY_MARKERS];
			short found = object_find_markers(vehicle, seat->entry_marker_name, markers, SEAT_ENTRY_MARKERS, false);
			printf("%sthe seat-entry test: vehicle 0x%lx seat %ld: flags 0x%lx, reach %.2f, facing limit %.2f, cone %.2f, speeds %.2f; %d entry markers",
				who, (unsigned long)vehicle, s, (unsigned long)seat->flag_bits, seat->entry_distance, seat->maximum_aim_angle,
				seat->maximum_approach_angle, seat->maximum_relative_speed, found);
			for (short m = 0; m < found; m++)
			{
				const real d[3] = {markers[m].matrix.position.x - centre.x, markers[m].matrix.position.y - centre.y,
					markers[m].matrix.position.z - centre.z};
				const real f[3] = {markers[m].matrix.forward.i, markers[m].matrix.forward.j, markers[m].matrix.forward.k};
				printf("%s at (%.2f %.2f %.2f) facing (%.2f %.2f %.2f)", m ? "," : ":",
					d[0] * forward[0] + d[1] * forward[1] + d[2] * forward[2], d[0] * left[0] + d[1] * left[1] + d[2] * left[2],
					d[0] * up[0] + d[1] * up[1] + d[2] * up[2], f[0] * forward[0] + f[1] * forward[1] + f[2] * forward[2],
					f[0] * left[0] + f[1] * left[1] + f[2] * left[2], f[0] * up[0] + f[1] * up[1] + f[2] * up[2]);
			}
			printf("\n");
		}
	}
}

#endif
