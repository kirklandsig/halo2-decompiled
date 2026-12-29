/* port: The system link game test checks whether a player can enter a
   vehicle from a given place. Start at seat_test_at_place for the host's
   prediction before it moves the player. Then see seat_check_frame for
   what each copy records when its player tries to enter.
   full_house_test.cpp includes this file too. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_SEAT_ENTRY_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_SEAT_ENTRY_H

#include "units.h"
#include "player_interaction.h"
#include "vector_products.h"

/* ---- the game's own rule for a seat ----
   X takes what the game's search offers the player in that tick
   (player_find_interaction_target 0x151110). Of a vehicle that is its best seat
   (unit_find_best_seat 0xc8bb0), and a seat counts only when all of this holds:
   1. It is open to such a unit (seat_offered_to).
   2. One of its entry markers, four at most, is in reach
      (vehicle_seat_is_in_reach 0xc6fb0). For that the marker must be near enough
      to the player's eyes, the player must look towards it, the marker must face
      the player, and their relative speed must be low enough
      (vehicle_seat_accepts_approach 0xc9040; how much of each is allowed is in
      the seat's definition).
   3. The unit has an animation for getting in.
   4. The vehicle takes it (vehicle_seat_can_take_unit 0xc92c0), or a friendly
      actor occupies the seat. Only a player who is not on a distributed
      client can ask the actor to get out through this interaction. For entry,
      the seat must be free, and no weapon in the unit's hands may rule it out. A boarding seat,
      if it leads to another seat, needs an enemy in that seat. A boarding
      seat with no target needs an enemy aboard only if requires_enemy is set.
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

/* The line from the player to the vehicle uses vehicle_seat_can_take_unit's flags. */
static const long SEAT_LINE_RAY = k_collision_geometry_and_objects_mask | k_collision_machine_flag;

enum { SEAT_ENTRY_MARKERS = 4 };	/* as many as vehicle_seat_is_in_reach looks at */

/* the first rule: whether the seat is open to such a unit at all */
static bool seat_offered_to(const byte *vehicle_object, const s_unit_seat_definition *seat, const byte *unit_object)
{
	const s_unit_record *vehicle = (const s_unit_record *)vehicle_object, *unit = (const s_unit_record *)unit_object;
	const s_seat_definition_flags &flags = seat->flags;
	bool player = unit->controlling_player != NONE;
	if (player && ((vehicle->state_flags >> _unit_block_player_entry_bit) & 1))
		return false;
	if (player ? flags.excludes_players : flags.excludes_nonplayers)
		return false;
	if (flags.requires_driver && vehicle->driver_index == NONE)
		return false;
	return true;
}

/* Returns true if the boarding rules and the weapons in both hands allow
   the unit to enter this seat in an empty vehicle. It follows
   vehicle_seat_can_take_unit (0xc92c0) with no riders aboard.
   seat_test_at_place checks the clear line to the vehicle separately. */
static bool seat_open_when_empty(const s_unit_seat_definition *seat, const byte *unit_object)
{
	const s_unit_record *unit = (const s_unit_record *)unit_object;
	const s_seat_definition_flags &flags = seat->flags;
	if (flags.is_boarding_seat)
	{
		if (seat->boarding_target_seat != NONE || flags.requires_enemy)
			return false;
	}
	for (long hand = 0; hand < k_unit_hand_count; hand++)
	{
		long slot = unit->weapon_slots[hand];
		long weapon = slot >= 0 && slot < k_unit_weapon_slot_count ? unit->weapon_object_indices[slot] : NONE;
		if (weapon != NONE && ((flags.can_steer && weapon_prevents_driver_seat(weapon)) ||
			(flags.controls_weapon && weapon_prevents_gunner_seat(weapon))))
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
static real vector_angle(const vector3f &a, const vector3f &b)
{
	if (a.i == b.i && a.j == b.j && a.k == b.k)
		return 0.0f;
	real d = dot3f(&a, &b);
	d = d < -1.0f ? -1.0f : d > 1.0f ? 1.0f : d;
	return (real)acos((double)d);
}

/* fills in the test of one marker, for eyes at a point and a facing */
static void evaluate_seat_marker(const s_unit_seat_definition *seat, long seat_index, const s_object_marker *marker, const real *eye,
	const real *facing, s_seat_marker_test *test)
{
	vector3f way = {{marker->matrix.position.x - eye[0], marker->matrix.position.y - eye[1], marker->matrix.position.z - eye[2]}};
	real length = (real)sqrt((double)length_sq3f(&way));
	if (!(fabs(length) < 0.0001f))
	{
		real scale = 1.0f / length;
		way.i *= scale;
		way.j *= scale;
		way.k *= scale;
	}
	else
		length = 0.0f;
	const vector3f looking = {{facing[0], facing[1], facing[2]}};
	test->seat = seat_index;
	test->distance = length;
	test->reach = seat->entry_distance;
	test->facing = vector_angle(looking, way);
	test->facing_limit = seat->maximum_aim_angle;
	test->cone = 3.1415927f - vector_angle(marker->matrix.forward, way);
	test->cone_limit = seat->maximum_approach_angle;
	test->failed = 0;
	test->excess = 0.0f;
	/* each test is written the game's way round, so that a NaN fails it too */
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

/* Returns true if an entry marker passes all three tests for the given eye
   position and facing. It checks seats the unit may use. With open_only it
   also requires the seat to be open when nobody rides the vehicle.
   best gets the first passing marker's results. If none passes, it gets the
   results with the fewest failed tests. A tie goes to the smaller sum of
   the amounts over the limits. If no marker is tested, best->seat is NONE. */
static bool seat_markers_test(long vehicle, const byte *unit_object, const real *eye, const real *facing,
	s_seat_marker_test *best, bool open_only = false)
{
	byte *object = object_data(vehicle);
	bool passes = false;
	memset(best, 0, sizeof(*best));
	best->seat = NONE;
	if (!object || !unit_object)
		return false;
	long count = vehicle_seats(object);
	for (long s = 0; s < count && !passes; s++)
	{
		const s_unit_seat_definition *seat = seat_definition(object, s);
		if (!seat || !seat_offered_to(object, seat, unit_object) || (open_only && !seat_open_when_empty(seat, unit_object)))
			continue;
		s_object_marker markers[SEAT_ENTRY_MARKERS];
		short found = object_find_markers(vehicle, seat->entry_marker_name, markers,
			SEAT_ENTRY_MARKERS, false);
		for (short m = 0; m < found && !passes; m++)
		{
			s_seat_marker_test test;
			evaluate_seat_marker(seat, s, &markers[m], eye, facing, &test);
			if (best->seat == NONE || test.failed < best->failed ||
				(test.failed == best->failed && test.excess < best->excess))
				*best = test;
			passes = test.failed == 0;
		}
	}
	return passes;
}

/* Writes the marker result starting at text. To keep a facing description
   already in a seat_reason_text, pass a pointer to its terminating zero. */
static void seat_marker_text(char *text, const s_seat_marker_test *test)
{
	if (test->seat == NONE)
		sprintf(text, "no entry marker of a seat it may have");
	else
		sprintf(text, "the nearest entry marker to passing is seat %ld's: %.2f from the eye (reach %.2f), facing off %.2f (limit %.2f), its cone %.2f (limit %.2f)",
			test->seat, test->distance, test->reach, test->facing, test->facing_limit, test->cone, test->cone_limit);
}

/* How high above the ground a standing player has its eyes, and its middle, from
   which its line to the vehicle goes. 0 until it was measured */
static real seat_eye_height;
static real seat_line_height;
static long seat_eye_measures;

/* measures them on players on foot who do not crouch and whose vertical speed
   is at most 0.05. It needs ground below them and both heights within range.
   The last accepted measure stays */
static void measure_eye_height(void)
{
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		real position[3], ground_z = 0.0f;
		long unit_index = player_unit_on_foot(i, position);
		if (unit_index == NONE)
			continue;
		byte *unit = object_data(unit_index);
		vector3f velocity;
		object_root_read_velocities(unit_index, &velocity, NULL);
		if (((const s_unit_record *)unit)->crouch != 0.0f || fabs(velocity.k) > 0.05f)
			continue;
		if (!ground_at(position[0], position[1], position[2], &ground_z, unit_index))
			continue;
		point3f eye, line;
		unit_get_eye_position(unit_index, &eye);
		object_get_center_of_mass(unit_index, &line);
		real height = eye.z - ground_z, line_height = line.z - ground_z;
		if (height > 0.2f && height < 2.0f && line_height > 0.0f && line_height < 2.0f)
		{
			if (!seat_eye_measures)
				printf("%sthe seat-entry test: a standing player's eye is %.3f above the ground under it, its line's point %.3f (%.3f across from its position; player %ld)\n",
					who, height, line_height, horizontal_step(line.n, position), i);
			seat_eye_height = height;
			seat_line_height = line_height;
			seat_eye_measures++;
		}
	}
}

/* Predicts whether the game offers the player a seat in the vehicle from
   this point on the ground. Returns false if a rule above rules out entry
   and writes the reason in why, a buffer of 512 bytes. Returns true if the
   place passes or if the test cannot judge because the unit is missing or
   the eye height is still unknown. */
static bool seat_test_at_place(long vehicle, long unit_index, const real *ground, seat_reason_text &why)
{
	byte *unit = object_data(unit_index);
	if (!unit || seat_eye_height <= 0.0f)
	{
		sprintf(why, "the eye's height is not measured yet: not judged");
		return true;
	}

	/* its copy will turn it to the nearest vehicle a try may use (face_seat_vehicle) */
	long vehicles[MAXIMUM_VEHICLES];
	long count = seat_vehicles(vehicles);
	s_vehicle_facing nearest = nearest_vehicle_from(ground, vehicles, count);
	if (nearest.vehicle == NONE)
	{
		sprintf(why, "no vehicle a try may use within %.0f there: its copy would not ask", SEAT_NEAR);
		return false;
	}

	/* a marker in reach, of a seat that is open */
	const real eye[3] = {ground[0], ground[1], ground[2] + seat_eye_height};
	s_seat_marker_test best;
	if (!seat_markers_test(vehicle, unit, eye, nearest.forward.n, &best, true))
	{
		int n = nearest.vehicle == vehicle ? sprintf(why, "facing it, of the seats open while nobody rides it ") :
			sprintf(why, "facing vehicle 0x%lx, %.2f away, of the seats open while nobody rides it ", (unsigned long)nearest.vehicle, nearest.distance);
		if (n > 0)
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
	vector3d_from_points3d(&from, &to, &along);
	s_collision_test_result result = {};
	result.material_type = NONE;
	if (collision_trace_line(SEAT_LINE_RAY, &from, &along, unit_index, vehicle, &result))
	{
		sprintf(why, "seat %ld's marker passes, but the line from there to the vehicle hits something (kind %ld) %.2f of the way",
			best.seat, result.type, result.t);
		return false;
	}
	return true;
}

/* ---- the game's verdict on a try ----
   Each copy asks the game, in each frame in which its own player holds X at a
   vehicle, whether it lets the player into a seat, and holds this file's test of
   the markers beside it. So a try that ends with no seat can be told from one
   whose place was a bad one. The try under way: */
struct s_seat_check
{
	long number;
	long vehicle;
	long frames;       /* frames with X held at a vehicle */
	long offered;      /* frames in which the game's search offered a seat */
	long markers;      /* a seat was in reach (vehicle_seat_is_in_reach) */
	long refused;      /* in reach but the vehicle refused all such seats */
	long enterable;    /* the game allowed entry to at least one seat */
	long open;         /* this file's test passed for a seat open in an empty vehicle */
	long differs;      /* disagreements after allowing for relative speed */
	bool sat;
	real max_relative_speed;

	/* The last frame with X held at the vehicle. */
	s_player_action_target_reference offer;  /* kind is an e_interaction_kind */
	point3f eye;
	vector3f facing;
	s_seat_marker_test open_nearest;
};

static s_seat_check seat_check;

/* and in this game: */
static long checks_printed_sat;	/* the tries with a seat that were told of; three are, to compare */
static long game_refused_tries;	/* the tries with no seat in which the game let the player into none in any frame */
static long game_enterable_tries;	/* and those in which it did in some frame */

/* Clear the last try without reporting it when a new game starts. */
static void reset_seat_check(void)
{
	seat_check = s_seat_check();
	seat_check.number = seat_check.vehicle = NONE;
	seat_check.offer.index = seat_check.offer.vehicle_seat_index = NONE;
}

/* Finishes the current try and clears its record. Only tries with a recorded
   frame of X held at a vehicle count. It reports every try without a seat
   and the first three with a seat for comparison. It counts tries without
   a seat separately according to whether the game's reach and entry tests
   ever allowed the player into a seat. */
static void seat_check_end(void)
{
	const s_seat_check &attempt = seat_check;
	bool held = attempt.number != NONE && attempt.frames > 0;
	if (held && (!attempt.sat || checks_printed_sat < 3))
	{
		seat_reason_text nearest;
		seat_marker_text(nearest, &attempt.open_nearest);
		printf("%sseat try %ld at vehicle 0x%lx: %s; X held in %ld frames, the game's own search offered a seat in %ld (the last: priority %d, object 0x%lx, seat %d), its marker test held in %ld, its leave refused in %ld, both let the player into a seat in %ld; this file's place test disagreed with the marker test in %ld, passed for a seat open with no rider in %ld; at the last: the eye at (%.3f %.3f %.3f), facing (%.2f %.2f %.2f), of the seats open with no rider %s; speeds apart %.2f at most\n",
			who, attempt.number, (unsigned long)attempt.vehicle, attempt.sat ? "it got a seat" : "no seat",
			attempt.frames, attempt.offered, attempt.offer.kind, (unsigned long)attempt.offer.index,
			attempt.offer.vehicle_seat_index, attempt.markers, attempt.refused, attempt.enterable, attempt.differs,
			attempt.open, attempt.eye.x, attempt.eye.y, attempt.eye.z, attempt.facing.i, attempt.facing.j,
			attempt.facing.k, nearest, attempt.max_relative_speed);
		if (attempt.sat)
			checks_printed_sat++;
	}
	if (held && !attempt.sat)
	{
		if (attempt.enterable)
			game_enterable_tries++;
		else
			game_refused_tries++;
	}
	reset_seat_check();
}

/* Records one frame of this copy's seat try: what the game's search offers the
   player, what this file's marker test says, and what the game's own reach and
   entry tests say. A new this_try first ends the try before it (seat_check_end).
   holding: the player holds X at that vehicle, and has no seat. Without it only
   seated is noted. seated: the player has a seat */
static void seat_check_frame(long own, long this_try, bool holding, long vehicle, bool seated)
{
	if (this_try != seat_check.number)
	{
		seat_check_end();
		seat_check.number = this_try;
	}
	if (seated)
		seat_check.sat = true;
	long unit_index = holding ? player_unit(own, NULL) : NONE;
	byte *unit = object_data(unit_index), *object = object_data(vehicle);
	if (!unit || !object)
		return;
	seat_check.frames++;
	seat_check.vehicle = vehicle;

	/* what the game's search offers: an s_player_action_target, which begins
	   with the thing to take */
	s_player_action_target offer = {};
	player_find_interaction_target(own, &offer);
	seat_check.offer = offer.reference;
	if (offer.reference.kind >= _interaction_friendly_occupied_seat && offer.reference.kind <= _interaction_boarding_seat)
		seat_check.offered++;

	/* this file's test of the markers */
	unit_get_eye_position(unit_index, &seat_check.eye);
	seat_check.facing = ((const s_unit_record *)unit)->aim_direction;
	s_seat_marker_test nearest;
	bool place = seat_markers_test(vehicle, unit, seat_check.eye.n, seat_check.facing.n, &nearest);
	if (seat_markers_test(vehicle, unit, seat_check.eye.n, seat_check.facing.n, &seat_check.open_nearest, true))
		seat_check.open++;

	/* and the game's own two, for each seat the player may have */
	bool markers = false, can_enter = false;
	long count = vehicle_seats(object);
	for (long s = 0; s < count; s++)
	{
		const s_unit_seat_definition *seat = seat_definition(object, s);
		if (!seat || !seat_offered_to(object, seat, unit) || !vehicle_seat_is_in_reach(vehicle, unit_index, (short)s))
			continue;
		markers = true;
		long blocker = NONE;
		bool boarding = false;
		if (vehicle_seat_can_take_unit(unit_index, vehicle, (short)s, &blocker, &boarding))
			can_enter = true;
	}
	if (markers)
		seat_check.markers++;
	if (markers && !can_enter)
		seat_check.refused++;
	if (can_enter)
		seat_check.enterable++;

	/* Compare the two marker tests. Only the game checks relative speed.
	   If only this file's test passes, count the disagreement only when
	   the player's speed relative to the vehicle is below 0.05.
	   If only the game's test passes, always count the disagreement. */
	vector3f unit_velocity, vehicle_velocity;
	object_root_read_velocities(unit_index, &unit_velocity, NULL);
	object_root_read_velocities(vehicle, &vehicle_velocity, NULL);
	real relative_speed = separation(unit_velocity.n, vehicle_velocity.n);
	if (relative_speed > seat_check.max_relative_speed)
		seat_check.max_relative_speed = relative_speed;
	if ((markers && !place) || (place && !markers && relative_speed < 0.05f))
		seat_check.differs++;
}

/* the host, once after a varied actions test of more than 33 seconds:
   a line for each seat of each low vehicle, with what its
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
		const s_object_common_datum *body = (const s_object_common_datum *)object;
		vector3f left;
		cross3f_staged(&body->up, &body->forward, &left);
		point3f centre;
		object_get_world_position(vehicle, &centre);
		long count = vehicle_seats(object);
		for (long s = 0; s < count; s++)
		{
			const s_unit_seat_definition *seat = seat_definition(object, s);
			if (!seat)
				continue;
			s_object_marker markers[SEAT_ENTRY_MARKERS];
			short found = object_find_markers(vehicle, seat->entry_marker_name, markers, SEAT_ENTRY_MARKERS, false);
			printf("%sthe seat-entry test: vehicle 0x%lx seat %ld: flags 0x%lx, reach %.2f, facing limit %.2f, cone %.2f, speeds %.2f; %d entry markers",
				who, (unsigned long)vehicle, s, (unsigned long)seat->flag_bits, seat->entry_distance, seat->maximum_aim_angle,
				seat->maximum_approach_angle, seat->maximum_relative_speed, found);
			for (short m = 0; m < found; m++)
			{
				vector3f offset;
				vector3d_from_points3d(&centre, &markers[m].matrix.position, &offset);
				const vector3f *facing = &markers[m].matrix.forward;
				printf("%s at (%.2f %.2f %.2f) facing (%.2f %.2f %.2f)", m ? "," : ":",
					dot3f(&offset, &body->forward), dot3f(&offset, &left), dot3f(&offset, &body->up),
					dot3f(facing, &body->forward), dot3f(facing, &left), dot3f(facing, &body->up));
			}
			printf("\n");
		}
	}
}

#endif
