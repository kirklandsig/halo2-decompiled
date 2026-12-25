/* port: the system link game test: whether the game would offer a player a
   seat from a place, by its own test. system_link_game_test.cpp includes this
   file and nothing else does. */

/* ---- the game's own seat-entry test ----
   A rule of distances alone leaves misses (a player put in the 2.5 gap
   between two of map E's three side-by-side vehicles holds X, turns to
   the nearer one and gets no seat), so the seat tries judge a place by
   the game's own test. A player's X
   takes the target the game's own search offers it (player_find_interaction_target
   0x151110, which the player's control calls each tick; the press goes
   to player_interaction_use_target 0x151c90). For a vehicle that is the best seat
   unit_find_best_seat 0xc8bb0 finds (through unit_get_enterable_seat 0xc8ef0), and a
   seat is one only when
   - the unit may have it at all (unit_find_best_seat): a unit whose +0x13c is
     set (a player's) none of a vehicle whose +0x134 has bit 12, and a
     seat whose flags lack bit 16 (bit 17 for a unit whose +0x13c is
     NONE); a seat with bit 9 only once the vehicle has a driver (+0x248);
   - vehicle_seat_is_in_reach 0xc6fb0 holds: for one of the seat's entry markers (at
     most four, the marker named at the seat's +0xc, object_find_markers
     0xb8d30, in the world), vehicle_seat_accepts_approach 0xc9040: the marker nearer the
     unit's eye point (unit_get_eye_position 0xcafc0) than the seat's +0x98, the
     angle between the unit's facing (its +0x168) and the way to the
     marker no more than the seat's +0xa0, the marker facing the unit (pi
     less the angle between its forward and that way no more than the
     seat's +0x9c), and the unit's and the vehicle's speeds no further
     apart than the seat's +0xa4;
   - the unit has an entry animation for it, and vehicle_seat_can_take_unit 0xc92c0
     lets it in: the seat free, the unit's weapons fit it, the riders
     right for it (a grouped seat, flags bit 11, with a partner seat at
     its +0x3e only beside a rider of another team in that seat: the
     seats a player boards; one with no partner and bit 14 only with
     such a rider aboard; any other seat only with no such rider aboard),
     and for a player a clear line from its point (object_get_center_of_mass
     0xb9ef0) to the vehicle's, by the game's ray with the flags 0x80080d,
     the unit and the vehicle left out.
   The host judges each place of the table by all but the animation, with
   the eye and the line's point at the place and the facing its copy will
   give it there (both at rest), for the vehicle as a seat try finds it,
   with no rider (seat_vehicles); the copies check what the game's own
   calls say once their players stand there (seat_check_frame). A
   test by the markers alone refuses nothing: on
   the low vehicles of maps E and B only one seat (the driver's, seat 0)
   is open while nobody rides them, its marker is near the middle with a
   reach of 1.25, and the boarding seats' markers (reach 1.5 to 3) passed
   in every frame of every try that got no seat, where vehicle_seat_can_take_unit
   refused them */
bool __stdcall vehicle_seat_is_in_reach(long unit_index, long a, short seat_index);
bool __stdcall vehicle_seat_can_take_unit(long unit_index, long vehicle_index, short seat_index, long *blocker_index, bool *grouped);
void unit_get_eye_position(long unit_index, point3f *position);
void __stdcall player_find_interaction_target(long player_index, void *output);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
point3f *object_get_center_of_mass(long object_index, point3f *result);
bool weapon_prevents_driver_seat(long weapon_index);
bool weapon_prevents_gunner_seat(long weapon_index);

static const long SEAT_LINE_RAY = 0x80080d;	/* vehicle_seat_can_take_unit's flags for a player's line to the vehicle */

enum { SEAT_ENTRY_MARKERS = 4 };	/* as many as vehicle_seat_is_in_reach asks object_find_markers for */

/* a seat's 0xb0 bytes in the vehicle's tag (vehicle_seats), or NULL */
static const byte *seat_definition(const byte *object, long seat)
{
	long definition_index = *(const long *)object;
	const byte *definition = g_tag_instances && definition_index != NONE ? g_tag_instances[definition_index & 0xffff].bytes : NULL;
	if (!definition || seat < 0 || seat >= *(const long *)(definition + 0x1c8))
		return NULL;
	const byte *seats = *(byte *const *)(definition + 0x1cc);
	return seats ? seats + seat * 0xb0 : NULL;
}

/* whether unit_find_best_seat looks at a seat's markers for this unit at all */
static bool seat_offered_to(const byte *vehicle_object, const byte *seat, const byte *unit_object)
{
	dword flags = *(const dword *)seat;
	bool player = *(const long *)(unit_object + 0x13c) != NONE;
	if (player && ((*(const dword *)(vehicle_object + 0x134) >> 12) & 1))
		return false;
	if (player ? ((flags >> 16) & 1) : ((flags >> 17) & 1))
		return false;
	if (((flags >> 9) & 1) && *(const long *)(vehicle_object + 0x248) == NONE)
		return false;
	return true;
}

/* vehicle_seat_can_take_unit's leave but for the line, for a vehicle with no rider
   (the seats taken, the partners and the riders aboard all none): a
   grouped seat with a partner refused, one without a partner refused
   when its flags have bit 14; a seat with bit 2 refused while a weapon in
   one of the unit's two hands (the slots at its +0x212 and +0x213 of the
   four at +0x218) is one weapon_prevents_driver_seat 0x101380 holds for, a seat with
   bit 3 while one is one weapon_prevents_gunner_seat 0x1013e0 holds for */
static bool seat_open_when_empty(const byte *seat, const byte *unit_object)
{
	dword flags = *(const dword *)seat;
	if ((flags >> 11) & 1)
	{
		if (*(const short *)(seat + 0x3e) != NONE || ((flags >> 14) & 1))
			return false;
	}
	for (long hand = 0; hand < 2; hand++)
	{
		long slot = *(const signed char *)(unit_object + 0x212 + hand);
		long weapon = slot >= 0 && slot < 4 ? *(const long *)(unit_object + 0x218 + slot * 4) : NONE;
		if (weapon != NONE && ((((flags >> 2) & 1) && weapon_prevents_driver_seat(weapon)) || (((flags >> 3) & 1) && weapon_prevents_gunner_seat(weapon))))
			return false;
	}
	return true;
}

/* one entry marker against vehicle_seat_accepts_approach's three tests of place */
struct s_seat_marker_test
{
	long seat;		/* NONE: no marker looked at */
	real distance, reach;	/* from the eye; the seat's +0x98 */
	real facing, facing_limit;	/* the facing's angle to the way to the marker; the seat's +0xa0 */
	real cone, cone_limit;	/* pi less the marker forward's angle to that way; the seat's +0x9c */
	int failed;		/* how many of the three fail */
	real excess;		/* by how much, added up */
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

static void seat_marker_test(const byte *seat, long seat_index, const s_object_marker *marker, const real *eye,
	const real *facing, s_seat_marker_test *test)
{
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
	test->reach = *(const real *)(seat + 0x98);
	test->facing = vector_angle(facing, way);
	test->facing_limit = *(const real *)(seat + 0xa0);
	test->cone = 3.1415927f - vector_angle(forward, way);
	test->cone_limit = *(const real *)(seat + 0x9c);
	test->failed = 0;
	test->excess = 0.0f;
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

/* every entry marker of the vehicle's seats the unit may have (with
   open_only, only those seat_open_when_empty leaves open), for an eye
   point and a facing: whether one passes the three tests of place; *best
   gets that one, or the one nearest to passing */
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
		short found = object_find_markers(vehicle, *(const long *)(seat + 0xc), markers, SEAT_ENTRY_MARKERS, false);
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

static int seat_marker_text(char *text, const s_seat_marker_test *test)
{
	if (test->seat == NONE)
		return sprintf(text, "no entry marker of a seat it may have");
	return sprintf(text, "the nearest entry marker to passing is seat %ld's: %.2f from the eye (reach %.2f), facing off %.2f (limit %.2f), its cone %.2f (limit %.2f)",
		test->seat, test->distance, test->reach, test->facing, test->facing_limit, test->cone, test->cone_limit);
}

/* how high a standing player's eye point (unit_get_eye_position) and its line's
   point (object_get_center_of_mass) are above the ground under it, as the host
   measures them on the players themselves (on foot, not crouching, not
   falling; the last measure kept); 0 until there is one */
static real seat_eye_height;
static real seat_line_height;
static long seat_eye_measures;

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
		if (*(const real *)(unit + 0x2c4) != 0.0f || fabs(velocity.k) > 0.05f)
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

static bool seat_test_at_place(long vehicle, long unit_index, const real *ground, char *why, size_t why_size)
{
	byte *unit = object_data(unit_index);
	if (!unit || seat_eye_height <= 0.0f)
	{
		sprintf(why, "the eye's height is not measured yet: not judged");
		return true;
	}
	/* the facing its copy will give it there (face_seat_vehicle) */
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
	/* vehicle_seat_can_take_unit's line, from the unit's point at the place to the
	   vehicle's (its collision result's +0x24 set to NONE, as there) */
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
		struct { long type; real t; real point[3]; } hit;
	} result;
	memset(&result, 0, sizeof(result));
	*(short *)(result.bytes + 0x24) = NONE;
	if (collision_trace_line(SEAT_LINE_RAY, &from, &along, unit_index, vehicle, (s_collision_test_result *)&result))
	{
		sprintf(why, "seat %ld's marker passes, but the line from there to the vehicle hits something (kind %ld) %.2f of the way",
			best.seat, result.hit.type, result.hit.t);
		return false;
	}
	return true;
}

/* each copy, in each frame of a seat try while its own player holds X at
   a vehicle (pad_frame): the game's own verdict on that player where it
   stands. The game's own search (player_find_interaction_target: a seat when its
   priority is 4 to 6), the game's own marker test (vehicle_seat_is_in_reach) and
   leave (vehicle_seat_can_take_unit) for each seat of the vehicle the player may
   have, and this file's copy of the marker test's place part
   (seat_markers_test) beside them; one line as a try's presses end with
   no seat (a few lines for tries that got one, to compare). A try with
   no frame in which the game's own two calls let the player into some
   seat is one whose place the game's own test refuses */
static long check_try = NONE;
static long check_vehicle = NONE;
static long check_frames;	/* frames of the try with X held at a vehicle */
static long check_offered;	/* of them, frames the game's own search offered a seat */
static long check_markers;	/* frames vehicle_seat_is_in_reach held for a seat of the vehicle */
static long check_refused;	/* frames vehicle_seat_can_take_unit refused every seat whose markers held */
static long check_enterable;	/* frames both let it into some seat */
static long check_open;		/* frames this file's place test passed for a seat open while nobody rides the vehicle */
static long check_differs;	/* frames this file's place test and vehicle_seat_is_in_reach disagreed */
static bool check_sat;
static short check_priority;
static short check_seat;
static long check_object = NONE;
static real check_speeds;	/* how far apart the unit's and the vehicle's speeds were, at most */
static real check_eye[3];
static real check_facing[3];
static s_seat_marker_test check_nearest;
static s_seat_marker_test check_open_nearest;
static long checks_printed_sat;
static long game_refused_tries;	/* tries with no seat whose place the game's own test refused (no frame with check_enterable) */
static long game_offered_tries;	/* tries with no seat in which it let the player into some seat in a frame */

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
			check_speeds);
		if (check_sat)
			checks_printed_sat++;
	}
	if (check_try != NONE && check_frames > 0 && !check_sat)
	{
		if (check_enterable)
			game_offered_tries++;
		else
			game_refused_tries++;
	}
	check_try = NONE;
	check_vehicle = check_object = NONE;
	check_frames = check_offered = check_markers = check_refused = check_differs = check_enterable = check_open = 0;
	check_sat = false;
	check_priority = 0;
	check_seat = NONE;
	check_speeds = 0.0f;
}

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
	byte offer[16];
	memset(offer, 0, sizeof(offer));
	player_find_interaction_target(own, offer);
	check_priority = *(const short *)offer;
	check_seat = *(const short *)(offer + 2);
	check_object = *(const long *)(offer + 4);
	if (check_priority >= 4 && check_priority <= 6)
		check_offered++;
	point3f eye;
	unit_get_eye_position(unit_index, &eye);
	check_eye[0] = eye.x;
	check_eye[1] = eye.y;
	check_eye[2] = eye.z;
	memcpy(check_facing, unit + 0x168, sizeof(check_facing));
	bool place = seat_markers_test(vehicle, unit, check_eye, check_facing, &check_nearest);
	if (seat_markers_test(vehicle, unit, check_eye, check_facing, &check_open_nearest, true))
		check_open++;
	bool markers = false, leave = false;
	long count = vehicle_seats(object);
	for (long s = 0; s < count; s++)
	{
		const byte *seat = seat_definition(object, s);
		if (!seat || !seat_offered_to(object, seat, unit) || !vehicle_seat_is_in_reach(vehicle, unit_index, (short)s))
			continue;
		markers = true;
		long blocker = NONE;
		bool grouped = false;
		if (vehicle_seat_can_take_unit(unit_index, vehicle, (short)s, &blocker, &grouped))
			leave = true;
	}
	if (markers)
		check_markers++;
	if (markers && !leave)
		check_refused++;
	if (leave)
		check_enterable++;
	vector3f unit_velocity, vehicle_velocity;
	object_root_read_velocities(unit_index, &unit_velocity, NULL);
	object_root_read_velocities(vehicle, &vehicle_velocity, NULL);
	real dx = unit_velocity.i - vehicle_velocity.i, dy = unit_velocity.j - vehicle_velocity.j,
		dz = unit_velocity.k - vehicle_velocity.k;
	real speeds = (real)sqrt((double)(dx * dx + dy * dy + dz * dz));
	if (speeds > check_speeds)
		check_speeds = speeds;
	/* this file's test is the place part alone (vehicle_seat_is_in_reach also asks
	   for the speeds): a place it passes counts against the game's only
	   with the player at rest */
	if ((markers && !place) || (place && !markers && speeds < 0.05f))
		check_differs++;
}

/* the host, once a game: each low seat vehicle's seats as the seat-entry
   test reads them, and where their entry markers are now, in the
   vehicle's own frame (forward, left, up from object_get_world_position's point) and
   which way they face */
static void seat_entries_report(void)
{
	real lowest = 0.0f;
	for (long k = 0; k < first_count; k++)
		if (k == 0 || first_places[k][2] < lowest)
			lowest = first_places[k][2];
	for (long k = 0; k < first_count; k++)
	{
		long vehicle = first_vehicles[k];
		byte *object = object_data(vehicle);
		if (!object || first_places[k][2] > lowest + SEAT_RAISED)
			continue;
		const real *forward = (const real *)(object + 0x70), *up = (const real *)(object + 0x7c);
		const real left[3] = {up[1] * forward[2] - up[2] * forward[1], up[2] * forward[0] - up[0] * forward[2],
			up[0] * forward[1] - up[1] * forward[0]};
		point3f centre;
		object_get_world_position(vehicle, &centre);
		long count = vehicle_seats(object);
		for (long s = 0; s < count; s++)
		{
			const byte *seat = seat_definition(object, s);
			if (!seat)
				continue;
			s_object_marker markers[SEAT_ENTRY_MARKERS];
			short found = object_find_markers(vehicle, *(const long *)(seat + 0xc), markers, SEAT_ENTRY_MARKERS, false);
			printf("%sthe seat-entry test: vehicle 0x%lx seat %ld: flags 0x%lx, reach %.2f, facing limit %.2f, cone %.2f, speeds %.2f; %d entry markers",
				who, (unsigned long)vehicle, s, (unsigned long)*(const dword *)seat, *(const real *)(seat + 0x98),
				*(const real *)(seat + 0xa0), *(const real *)(seat + 0x9c), *(const real *)(seat + 0xa4), found);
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

/* the host, once a cycle, when the shooter sits: every other player whose
   unit rides in nothing is put FIRE_AHEAD[0] from the shooter's vehicle,
   FIRE_APART from each other, facing it, with the calls the seat tries
   use. The way out from the vehicle is the first of its forward and then
   each eighth of a turn either side of it, then behind it, that has the
   ground under the place and, for each of the others' places, nothing
   between FIRE_MUZZLE above the vehicle's origin and FIRE_AIM above the
   ground there (the point the shooter aims at) for the game's ray with
   the projectile's flags. A wall or a building on the way stops the
   shots; so does the edge of the platform a turret
   stands on (on map E, a line from 1.2 up passed over it, and
   so did one to the middle between the two places, while the shots at
   the farther of them hit the edge 3 from the turret). Each way is tried
   with the others side by side across it, then moved FIRE_APART to its
   left and then to its right (on map E, the level 6.5 ahead of
   a vehicle stopped the line to the right-hand place, and the left-hand
   one was clear). When no way out is clear at that distance, the same ways are
   tried at each farther one of FIRE_AHEAD; when none is clear at any, the
   others stand at the first distance in the vehicle's forward.
   Every place also keeps the place rules (place_refused): a
   way with a place in a kill volume or within PLACE_APART of a player
   that stays is passed over like one that is not clear; when no way is
   clear, the forward is taken only if its places keep the rules, or else
   the first way with the ground there whose places do, and when none
   does nobody is put (the cycle's placed is -1) */
static bool shot_line_clear(long shooter, long vehicle, const point3f *centre, real distance, real x, real y, real across,
	real ground_z, s_ray_hit *what = NULL)
{
	point3f from;
	vector3f along;
	real px = centre->x + x * distance - y * across, py = centre->y + y * distance + x * across, z = ground_z;
	if (!ground_at(px, py, ground_z, &z))
		z = ground_z;
	from.x = centre->x;
	from.y = centre->y;
	from.z = centre->z + FIRE_MUZZLE;
	along.i = px - from.x;
	along.j = py - from.y;
	along.k = z + FIRE_AIM - from.z;
	return !collision_ray(SHOT_RAY, &from, &along, vehicle, player_unit(shooter, NULL), NULL, what);
}

/* the fire's place t of count in front of a vehicle: FIRE_APART apart
   across the way (x, y) at a distance from the vehicle's origin, moved
   shift to the side; on the ground under it, or at ground_z when there is
   none within 4 */
static void front_place(const point3f *centre, real x, real y, real distance, real shift, long t, long count, real ground_z,
	real *place)
{
	real across = shift + ((real)t - (real)(count - 1) * 0.5f) * FIRE_APART;
	place[0] = centre->x + x * distance - y * across;
	place[1] = centre->y + y * distance + x * across;
	if (!ground_at(place[0], place[1], ground_z, &place[2]))
		place[2] = ground_z;
}

/* whether all of a way's places keep the rules (place_refused; they are
   FIRE_APART from each other already): PLACE_TAKEN, or why the first that
   does not is refused, and where it is */
static int front_way_refused(const point3f *centre, real x, real y, real distance, real shift, long count, real ground_z,
	const bool *moving, real *where, long *volume)
{
	for (long t = 0; t < count; t++)
	{
		real place[3];
		front_place(centre, x, y, distance, shift, t, count, ground_z, place);
		int reason = place_refused(place, moving, NULL, 0, volume);
		if (reason != PLACE_TAKEN)
		{
			memcpy(where, place, sizeof(place));
			return reason;
		}
	}
	return PLACE_TAKEN;
}

static long place_before_vehicle(long shooter, long vehicle)
{
	static const int turns[8] = {0, 1, -1, 2, -2, 3, -3, 4};
	byte *object = object_data(vehicle);
	if (!object)
		return 0;
	point3f centre;
	object_get_world_position(vehicle, &centre);
	const real *vehicle_forward = (const real *)(object + 0x70);
	double heading = atan2((double)vehicle_forward[1], (double)vehicle_forward[0]);
	static const real shifts[3] = {0.0f, FIRE_APART, -FIRE_APART};
	real fx = 1.0f, fy = 0.0f, ground_z = centre.z, distance = FIRE_AHEAD[0], shift = 0.0f;
	int chosen = -1;
	long others[SAMPLED_PLAYERS], count = 0;
	bool moving[SAMPLED_PLAYERS] = {false, false, false, false};
	long refused[PLACE_REASONS] = {0, 0, 0, 0}, first_volume = NONE;
	real first_killing[3] = {0.0f, 0.0f, 0.0f};
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long parent = NONE;
		if (i != shooter && player_unit(i, &parent) != NONE && parent == NONE)
		{
			moving[i] = true;
			others[count++] = i;
		}
	}
	for (int a = 0; a < FIRE_DISTANCES && chosen < 0; a++)
	{
		for (int d = 0; d < 8 && chosen < 0; d++)
		{
			double angle = heading + (double)turns[d] * 0.7853982;
			real x = (real)cos(angle), y = (real)sin(angle);
			for (int m = 0; m < 3 && chosen < 0; m++)
			{
				real z = 0.0f;
				if (!ground_at(centre.x + x * FIRE_AHEAD[a] - y * shifts[m], centre.y + y * FIRE_AHEAD[a] + x * shifts[m], centre.z, &z))
					continue;
				bool clear = true;
				for (long t = 0; clear && t < count; t++)
					clear = shot_line_clear(shooter, vehicle, &centre, FIRE_AHEAD[a], x, y,
						shifts[m] + ((real)t - (real)(count - 1) * 0.5f) * FIRE_APART, z);
				if (!clear)
					continue;
				real where[3];
				long volume = NONE;
				int reason = front_way_refused(&centre, x, y, FIRE_AHEAD[a], shifts[m], count, z, moving, where, &volume);
				if (reason != PLACE_TAKEN)
				{
					refused[reason]++;
					note_refused(front_ways_refused, reason, where, volume);
					if (reason == PLACE_KILL_VOLUME && first_volume == NONE)
					{
						memcpy(first_killing, where, sizeof(first_killing));
						first_volume = volume;
					}
					continue;
				}
				chosen = d;
				fx = x;
				fy = y;
				ground_z = z;
				distance = FIRE_AHEAD[a];
				shift = shifts[m];
			}
		}
	}
	/* when no way is clear: the vehicle's forward at the first distance as
	   before, if its places keep the rules, or else the first way (in the
	   same order) with the ground there whose places do, its lines not
	   clear; when none does, nobody is put */
	real hx = (real)cos(heading), hy = (real)sin(heading);
	bool unclear_turned = false, put = true;
	if (chosen < 0)
	{
		fx = hx;
		fy = hy;
		real where[3];
		long volume = NONE;
		int reason = front_way_refused(&centre, fx, fy, distance, 0.0f, count, ground_z, moving, where, &volume);
		if (reason != PLACE_TAKEN)
		{
			refused[reason]++;
			note_refused(front_ways_refused, reason, where, volume);
			if (reason == PLACE_KILL_VOLUME && first_volume == NONE)
			{
				memcpy(first_killing, where, sizeof(first_killing));
				first_volume = volume;
			}
			put = false;
			for (int a = 0; a < FIRE_DISTANCES && !put; a++)
				for (int d = 0; d < 8 && !put; d++)
				{
					double angle = heading + (double)turns[d] * 0.7853982;
					real x = (real)cos(angle), y = (real)sin(angle);
					for (int m = 0; m < 3 && !put; m++)
					{
						real z = 0.0f;
						if (!ground_at(centre.x + x * FIRE_AHEAD[a] - y * shifts[m], centre.y + y * FIRE_AHEAD[a] + x * shifts[m], centre.z, &z) ||
							front_way_refused(&centre, x, y, FIRE_AHEAD[a], shifts[m], count, z, moving, where, &volume) != PLACE_TAKEN)
							continue;
						put = unclear_turned = true;
						fx = x;
						fy = y;
						ground_z = z;
						distance = FIRE_AHEAD[a];
						shift = shifts[m];
					}
				}
		}
	}
	if (refused[PLACE_KILL_VOLUME] + refused[PLACE_NEAR_PLAYER])
		printf("%sthe ways out from vehicle 0x%lx refused by the place rules: %ld with a place in a kill volume, %ld with one within %.0f of a player that stays\n",
			who, (unsigned long)vehicle, refused[PLACE_KILL_VOLUME], refused[PLACE_NEAR_PLAYER], PLACE_APART);
	if (first_volume != NONE)
		printf("%s  the first place in a kill volume: (%.3f %.3f %.3f), trigger volume %ld\n", who, first_killing[0],
			first_killing[1], first_killing[2], first_volume);
	/* the vehicle's nose up (or down, below 0) in degrees: a weapon its
	   driver fires points where the vehicle points */
	double nose = asin(vehicle_forward[2] < -1.0f ? -1.0 : vehicle_forward[2] > 1.0f ? 1.0 : (double)vehicle_forward[2]) * 57.29578;
	printf("%sthe way out from vehicle 0x%lx: %s, at %.0f, %.0f to the side (its nose %.1f degrees up)\n", who, (unsigned long)vehicle,
		!put ? "none is clear and none keeps the place rules: nobody is put" :
		unclear_turned ? "none is clear, and its forward breaks the place rules: the first way that keeps them, not clear" :
		chosen < 0 ? "none is clear, its forward" : chosen == 0 ? "its forward, clear" : "an eighth of a turn or more off its forward, clear",
		distance, shift, nose);
	for (int a = 0; chosen < 0 && a < FIRE_DISTANCES; a++)
	{
		/* what stops the forward lines, at each distance: the level, or an
		   object (a body or a weapon a killed player left there is one) */
		real z = centre.z;
		if (!ground_at(centre.x + hx * FIRE_AHEAD[a], centre.y + hy * FIRE_AHEAD[a], centre.z, &z))
		{
			printf("%s  at %.0f ahead: no ground\n", who, FIRE_AHEAD[a]);
			continue;
		}
		for (long t = 0; t < count; t++)
		{
			s_ray_hit what;
			memset(&what, 0, sizeof(what));
			real across = ((real)t - (real)(count - 1) * 0.5f) * FIRE_APART;
			if (shot_line_clear(shooter, vehicle, &centre, FIRE_AHEAD[a], hx, hy, across, z, &what))
				printf("%s  at %.0f ahead, %.1f to the side: clear\n", who, FIRE_AHEAD[a], across);
			else if (what.object_index != NONE)
			{
				byte *object = object_data(what.object_index);
				printf("%s  at %.0f ahead, %.1f to the side: object 0x%lx (type %d) %.0f%% of the way, at %.2f %.2f %.2f\n", who,
					FIRE_AHEAD[a], across, (unsigned long)what.object_index, object ? (int)object[0xaa] : -1, what.t * 100.0f,
					what.point[0], what.point[1], what.point[2]);
			}
			else
				printf("%s  at %.0f ahead, %.1f to the side: the level (hit %ld) %.0f%% of the way, at %.2f %.2f %.2f\n", who,
					FIRE_AHEAD[a], across, what.type, what.t * 100.0f, what.point[0], what.point[1], what.point[2]);
		}
	}
	if (!put)
	{
		front_unplaced++;
		return -1;
	}
	for (long t = 0; t < count; t++)
	{
		long unit_index = player_unit(others[t], NULL);
		real across = shift + ((real)t - (real)(count - 1) * 0.5f) * FIRE_APART;
		point3f place;
		vector3f forward;
		real ground[3];
		front_place(&centre, fx, fy, distance, shift, t, count, ground_z, ground);
		place.x = ground[0];
		place.y = ground[1];
		place.z = ground[2] + 0.3f;
		forward.i = -fx;
		forward.j = -fy;
		forward.k = 0.0f;
		object_detach_by_type(unit_index);
		object_set_position_and_axes(unit_index, &place, &forward, g_real_math_up3d, NULL, false);
		printf("%splayer %ld is put %.1f from vehicle 0x%lx (at %.3f %.3f %.3f), %.1f to the side, at %.3f %.3f %.3f, at game time %ld\n",
			who, others[t], distance, (unsigned long)vehicle, centre.x, centre.y, centre.z, across, place.x, place.y,
			place.z, g_game_time_globals ? g_game_time_globals->game_time : -1L);
	}
	return count;
}
