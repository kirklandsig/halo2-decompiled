/* port: one player takes a vehicle from another, in the full house
   (PORT_TEST_BOARD 1). full_house_test.cpp includes this file and nothing
   else does.

   A vehicle's seats come from its tag (0xb0 bytes each): some are only for
   who attacks the rider of another seat, whose number they name
   (vehicle_boarding_seats.cpp: bit 11 of the flags, and the seat at 0x3e).
   The host picks a vehicle that stands free and puts a player of one machine
   at the entry marker of its driver's seat. That player's copy turns to the
   marker and holds X. Once it drives, the host puts a player of another
   machine at the marker of a seat that attacks the driver's, and that copy
   does the same. The rest is the game's: a client asks the host for the seat
   (simulation_event_request_vehicle_entry), and the driver is thrown out. Bit
   13 of the attacker's seat says what comes then: the attacker drives, or it
   jumps off (unit_action_complete_boarding_transfer, 0xeb270). Who drives gets
   out with X some seconds later. Nobody shoots meanwhile.

   Every second time the driver drives on meanwhile, a push of the stick
   each second, and the other is put on its way, beside where it passes: X takes
   the seat only while the two are nearly as fast (the seat's +0xa4,
   vehicle_seat_accepts_approach 0xc9040). And in between the host lays a free
   vehicle on its roof and puts a player beside it, whose X turns it over
   (player_interaction_flip_vehicle 0x151c10; a client asks the host,
   simulation_event_request_vehicle_flip 0xa90e0).

   Every copy writes down who sits where, each time it changes (DIR/NAME-rides:
   the clock all copies share, the player, and -1 or the vehicle's number for
   all copies times 64 and the seat; and for each vehicle, 100 and its place in
   the table of what the copies share, 1 while it lies on its roof; the last line
   has -1 for the player), and the script lays them side by side. */

bool vehicle_is_overturned(long object_index);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear, vector3f const *angular);

enum
{
	BOARD_ASKS = 4500,	/* who was put at a vehicle holds X for so long at most */
	BOARD_DRIVES = 1500,	/* so long after somebody drives the other is put there, */
	BOARD_WAITS = 7000,	/* has so long to drive, */
	BOARD_LEAVES = 3000,	/* and gets out so long after */
	BOARD_RESTS = 2500,
	BOARD_PUSH = 450,	/* of each second a driver who drives on pushes the stick for so long */
	BOARD_ROOF = 1500,	/* so long after a vehicle was laid on its roof a player is put there, */
	BOARD_TURNS = 7000,	/* and has so long to turn it over */
	BOARD_SHARED = 1024,	/* the table's places */
	BOARD_VEHICLE = 100,	/* the keys of the vehicles in the list begin here */
	BOARD_NOTES = 8000
};

static const real BOARD_CLEAR = 0.85f;	/* so far from a vehicle's middle a player stands beside it */
static bool board_asked;		/* PORT_TEST_BOARD */
static struct { unsigned int clock; long player; long value; } board_notes[BOARD_NOTES];
static long board_note_count;
static long board_was[PLAYERS];
static bool board_known;
static signed char board_roof[BOARD_SHARED];	/* each vehicle: 1 on its wheels, 2 on its roof, 0 not looked at yet */
static unsigned int board_seen_until;

/* the tag's seat, or NULL: seat_definition; which seat attacks another */
static long board_seat_of(const byte *object, bool driver)
{
	long count = vehicle_seats(object), drives = NONE;
	for (long k = 0; k < count && drives == NONE; k++)
		if (*(const dword *)seat_definition(object, k) >> 2 & 1)
			drives = k;
	if (driver)
		return drives;
	for (long k = 0; k < count && drives != NONE; k++)
	{
		const byte *seat = seat_definition(object, k);
		if ((*(const dword *)seat >> 11 & 1) && *(const short *)(seat + 0x3e) == drives)
			return k;
	}
	return NONE;
}

/* the player that sits in a vehicle's seat, or NONE */
static long board_rider(long vehicle, long seat)
{
	for (long i = 0; i < PLAYERS; i++)
	{
		long parent = NONE, unit = player_unit(i, &parent);
		if (unit != NONE && parent == vehicle && *(const short *)(object_data(unit) + 0x1fc) == seat)
			return i;
	}
	return NONE;
}

/* a place on the ground, and the way from its eyes to an entry marker of the
   seat, where the marker would let a player in who looks that way
   (seat_marker_test) */
static bool board_place(long vehicle, long seat_index, real *place)
{
	byte *object = object_data(vehicle);
	const byte *seat = object ? seat_definition(object, seat_index) : NULL;
	s_object_marker markers[SEAT_ENTRY_MARKERS];
	short found = seat ? object_find_markers(vehicle, *(const long *)(seat + 0xc), markers, SEAT_ENTRY_MARKERS, false) : 0;
	point3f middle;
	object_get_world_position(vehicle, &middle);
	for (short m = 0; m < found; m++)
		for (long k = 0; k < 24; k++)
		{
			/* on the side the marker looks to, at three distances */
			static const int turns[8] = {0, 1, -1, 2, -2, 3, -3, 4};
			const vector3f &out = markers[m].matrix.forward;
			const point3f &at = markers[m].matrix.position;
			double angle = atan2((double)out.j, (double)out.i) + turns[k % 8] * 0.2617994;
			real reach = *(const real *)(seat + 0x98), apart = reach * (k < 8 ? 0.6f : k < 16 ? 0.8f : 0.4f);
			place[0] = at.x + apart * (real)cos(angle);
			place[1] = at.y + apart * (real)sin(angle);
			/* a marker can lie in the vehicle's middle: who is put into its body is pushed away */
			real clear = sqrtf((place[0] - middle.x) * (place[0] - middle.x) + (place[1] - middle.y) * (place[1] - middle.y));
			if (clear < BOARD_CLEAR || !ground_at(place[0], place[1], at.z, &place[2]) || kill_volume_at(place) != NONE)
				continue;
			real eye[3] = {place[0], place[1], place[2] + 0.62f}, way[3] = {at.x - eye[0], at.y - eye[1], at.z - eye[2]};
			real length = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
			if (length < 0.05f)
				continue;
			way[0] /= length;
			way[1] /= length;
			way[2] /= length;
			s_seat_marker_test test;
			seat_marker_test(seat, seat_index, &markers[m], eye, way, &test);
			if (test.failed)
				continue;
			/* and the clear line that the game asks for (vehicle_seat_can_take_unit, 0xc92c0) */
			point3f from;
			vector3f along;
			from.x = place[0];
			from.y = place[1];
			from.z = place[2] + 0.4f;
			along.i = middle.x - from.x;
			along.j = middle.y - from.y;
			along.k = middle.z - from.z;
			s_ray_hit what;
			if (!collision_ray(SEAT_LINE_RAY, &from, &along, vehicle, NONE, NULL, &what))
				return true;
		}
	return false;
}

/* ---- the gamepad of who was put at a vehicle ----

   a time that is kept as "not 0" is the odd millisecond at or before now: one
   after now would be a whole turn of the clock ago */

static struct { real at[3]; bool known; unsigned int asked; unsigned int drives; bool goes_on; short offered; real marker; } board_local[4];
static bool board_goes_on = true;	/* this copy's next driver drives on */
static long board_turned;	/* the vehicles that this copy's players asked to turn over: X with one on offer */

static void board_pad(long local, s_pad_state *pad)
{
	if (!board_asked)
		return;
	unsigned int now = port_link_test_milliseconds();
	pad->analog[1] = pad->analog[6] = pad->analog[7] = 0;	/* no blow, no grenade, no shot */
	long player = g_local_player_assignments ? g_local_player_assignments->entries[local] : NONE, parent = NONE;
	real at[3];
	long unit = player == NONE ? NONE : player_unit(player & 15, &parent);
	if (unit == NONE || !player_unit_position(player & 15, at) || !voice_player_is_alive(player & 15))
	{
		board_local[local].known = false;
		board_local[local].asked = board_local[local].drives = 0;
		return;
	}
	if (parent != NONE)
	{
		/* it sits still, and gets out again after it drove for a while */
		board_local[local].known = false;
		board_local[local].asked = 0;
		if (!board_local[local].drives)
		{
			board_local[local].drives = (now - 1) | 1;
			board_local[local].goes_on = board_goes_on;
			board_goes_on = !board_goes_on;
		}
		pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
		memset(pad->analog, 0, sizeof(pad->analog));
		unsigned int since = now - board_local[local].drives;
		if (board_local[local].goes_on && since < BOARD_DRIVES + BOARD_WAITS && since % 1000 < BOARD_PUSH)
		{
			pad->left_y = 32767;
			pad->right_x = 3000;		/* and round, to stay on the map */
		}
		if (since > BOARD_DRIVES + BOARD_WAITS + BOARD_LEAVES && since % 1500 < 700)
			pad->analog[2] = 255;		/* X */
		return;
	}
	board_local[local].drives = 0;
	if (board_local[local].known && separation(at, board_local[local].at) > 3.0f)
		board_local[local].asked = (now - 1) | 1;		/* the host has put it there */
	board_local[local].known = true;
	memcpy(board_local[local].at, at, sizeof(at));
	if (!board_local[local].asked || now - board_local[local].asked > BOARD_ASKS)
	{
		if (board_local[local].asked)
			printf("%splayer %ld got no seat: the game's own search offered it %d (4 to 6 are seats), the marker was %.2f from its eyes\n", who,
				player & 15, board_local[local].offered, board_local[local].marker);
		board_local[local].asked = 0;
		return;
	}
	long vehicles[MAXIMUM_VEHICLES], count = find_vehicles(vehicles), best = NONE;
	real nearest = 4.0f;
	for (long k = 0; k < count; k++)
	{
		point3f middle;
		object_get_world_position(vehicles[k], &middle);
		real there[3] = {middle.x, middle.y, middle.z};
		if (separation(at, there) < nearest)
		{
			nearest = separation(at, there);
			best = vehicles[k];
		}
	}
	byte *object = object_data(best);
	pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
	memset(pad->analog, 0, sizeof(pad->analog));
	if (!object)
		return;
	if (vehicle_is_overturned(best))
	{
		/* any side will do: it is offered to who stands near it */
		unsigned int into = (now - board_local[local].asked) % 900;
		if (into >= 100 && into < 700)
			pad->analog[2] = 255;
		struct { short priority; byte more[0x1e]; } flip;
		memset(&flip, 0, sizeof(flip));
		player_find_interaction_target(player, &flip);
		static unsigned int counted;
		if (flip.priority == 8 && into >= 100 && now - counted > 2000)
		{
			counted = now;
			board_turned++;
		}
		return;
	}
	long driver = board_seat_of(object, true);
	const byte *seat = seat_definition(object, board_rider(best, driver) == NONE ? driver : board_seat_of(object, false));
	s_object_marker markers[SEAT_ENTRY_MARKERS];
	short found = seat ? object_find_markers(best, *(const long *)(seat + 0xc), markers, SEAT_ENTRY_MARKERS, false) : 0;
	point3f eye;
	unit_get_eye_position(unit, &eye);
	vector3f along = {1.0f, 0.0f, 0.0f};
	nearest = 100.0f;
	for (short m = 0; m < found; m++)
	{
		vector3f way;
		way.i = markers[m].matrix.position.x - eye.x;
		way.j = markers[m].matrix.position.y - eye.y;
		way.k = markers[m].matrix.position.z - eye.z;
		real length = sqrtf(way.i * way.i + way.j * way.j + way.k * way.k);
		if (length < 0.05f || length >= nearest)
			continue;
		nearest = length;
		along.i = way.i / length;
		along.j = way.j / length;
		along.k = way.k / length;
	}
	if (nearest < 100.0f)
		player_control_point_view(local, &along);
	struct { short priority; byte flags; byte unknown03; long object_index; long more[4]; } offer;
	memset(&offer, 0, sizeof(offer));
	player_find_interaction_target(player, &offer);
	board_local[local].offered = offer.priority;
	board_local[local].marker = nearest;
	if ((now - board_local[local].asked) % 900 >= 100 && (now - board_local[local].asked) % 900 < 700)
		pad->analog[2] = 255;			/* X, held, and again */
}

/* ---- the host: a vehicle, its driver, and who takes it ---- */

static struct
{
	int step;			/* 0 rests, 1 waits for the driver, 2 lets it drive, 3 waits for the other, */
					/* 4 a vehicle lies on its roof, 5 waits for who turns it over */
	unsigned int since;
	unsigned int rest;		/* this step lasts so long */
	long vehicle;
	long driver;
	long other;
	long seat;			/* where the other got on, or NONE */
	real speed;			/* of the vehicle, when the other was put on its way */
	bool too_fast;			/* and it was faster than the seat takes at some time since */
} board_plan;
static long board_tries, board_seated, board_boarded, board_taken, board_thrown;
static long board_between[3];		/* done: by the host's player, to the host's player, between clients */
static long board_moving[3];		/* tries at one that drove on, those that got on, and those where it went too fast for the seat */
static long board_roofs[4];		/* vehicles laid on their roofs, turned over, by the host's player, by a client's */
static real board_speeds[2];		/* the slowest and the fastest one somebody got on, */
static real board_limit;		/* and how much faster than its rider-to-be a vehicle may be, by its seat */
static long board_turn;
static long board_rounds;		/* every third time a vehicle is laid on its roof */

static bool board_puts(long player, long vehicle, long seat)
{
	real place[3];
	return board_place(vehicle, seat, place) && objective_put(player, place);
}

/* the player of the given turn that can be put somewhere, on another machine
   than the given player */
static long board_player(long turn, long not_with)
{
	for (long k = 0; k < PLAYERS; k++)
	{
		long player = (turn + k) % PLAYERS, parent = NONE;
		if (player_unit(player, &parent) == NONE || parent != NONE || !voice_player_is_alive(player))
			continue;
		if (not_with == NONE || session()->players[player].member_index != session()->players[not_with].member_index)
			return player;
	}
	return NONE;
}

static real board_speed(long vehicle, real *along)
{
	vector3f linear, angular;
	object_root_read_velocities(vehicle, &linear, &angular);
	along[0] = linear.i;
	along[1] = linear.j;
	return sqrtf(linear.i * linear.i + linear.j * linear.j);
}

/* the other goes to the seat's side, or, when the vehicle drives, to where
   that side will be in half a second */
static bool board_puts_other(void)
{
	byte *object = object_data(board_plan.vehicle);
	real place[3], along[2];
	board_plan.speed = board_speed(board_plan.vehicle, along);
	if (!board_place(board_plan.vehicle, board_seat_of(object, false), place))
		return false;
	if (board_plan.speed > 0.3f)
	{
		place[0] += along[0] * 0.5f;
		place[1] += along[1] * 0.5f;
		if (!ground_at(place[0], place[1], place[2], &place[2]) || kill_volume_at(place) != NONE)
			return false;
	}
	return objective_put(board_plan.other, place);
}

/* a free vehicle that stands on its wheels is laid on its roof where it is */
static long board_overturn(void)
{
	long vehicles[MAXIMUM_VEHICLES], count = find_vehicles(vehicles);
	for (long k = 0; k < count; k++)
	{
		long vehicle = vehicles[(board_turn + k) % count];
		byte *object = object_data(vehicle);
		bool free = object && !vehicle_is_overturned(vehicle);
		for (long seat = 0; free && seat < vehicle_seats(object); seat++)
			free = board_rider(vehicle, seat) == NONE;
		if (!free || board_seat_of(object, true) == NONE)
			continue;
		point3f place;
		vector3f down = {0.0f, 0.0f, -1.0f}, forward = *(const vector3f *)(object + 0x70);
		object_get_world_position(vehicle, &place);
		place.z += 0.8f;
		real across = sqrtf(forward.i * forward.i + forward.j * forward.j);
		if (across < 0.5f)
			continue;
		forward.i /= across;
		forward.j /= across;
		forward.k = 0.0f;
		object_set_position_and_axes(vehicle, &place, &forward, &down, NULL, false);
		vector3f push = {0.0f, 0.0f, -0.5f};
		object_change_velocities_and_wake(vehicle, &push, NULL);
		return vehicle;
	}
	return NONE;
}

/* a place on the ground beside a vehicle, near enough to turn it over */
static bool board_beside(long vehicle, real *place)
{
	point3f middle;
	object_get_world_position(vehicle, &middle);
	for (long k = 0; k < 32; k++)
	{
		double angle = (double)((board_turn * 3 + k) % 16) * 0.3926991;
		real apart = k < 16 ? 1.2f : 0.9f;
		place[0] = middle.x + apart * (real)cos(angle);
		place[1] = middle.y + apart * (real)sin(angle);
		if (ground_at(place[0], place[1], middle.z, &place[2]) && fabsf(place[2] - middle.z) < 1.0f && kill_volume_at(place) == NONE)
			return true;
	}
	return false;
}

static void board_next(int step)
{
	board_plan.step = step;
	board_plan.since = port_link_test_milliseconds();
	board_plan.rest = BOARD_RESTS;
}

static void board_host_frame(void)
{
	unsigned int since = port_link_test_milliseconds() - board_plan.since;
	byte *object = board_plan.step ? object_data(board_plan.vehicle) : NULL;
	long driver_seat = object ? board_seat_of(object, true) : NONE;
	if (board_plan.step && !object)
		board_next(0);
	else if (board_plan.step == 0 && since >= board_plan.rest && board_rounds % 3 == 2)
	{
		board_plan.vehicle = board_overturn();
		board_rounds++;
		if (board_plan.vehicle == NONE)
			return;
		board_next(4);
	}
	else if (board_plan.step == 4 && since >= BOARD_ROOF)
	{
		real place[3];
		board_plan.other = board_player(board_rounds / 3 % session()->player_count, NONE);
		bool lies = vehicle_is_overturned(board_plan.vehicle);
		bool put = lies && board_plan.other != NONE && board_beside(board_plan.vehicle, place) && objective_put(board_plan.other, place);
		board_roofs[0] += put;
		board_next(put ? 5 : 0);
	}
	else if (board_plan.step == 5)
	{
		s_network_session_player *players = (s_network_session_player *)voice_get_players();
		if (!vehicle_is_overturned(board_plan.vehicle) && *(const real *)(object + 0x84) > 0.5f)
		{
			board_roofs[1]++;
			board_roofs[players[board_plan.other].member_index == voice_get_member_index() ? 2 : 3]++;
			board_next(0);
		}
		else if (since > BOARD_TURNS)
		{
			printf("%sthe vehicle %lx: player %ld did not turn it over\n", who, (unsigned long)*(long *)(object + 0xd4), board_plan.other);
			board_next(0);
		}
	}
	else if (board_plan.step == 0 && since >= board_plan.rest)
	{
		board_rounds++;
		/* everybody drives in turn, and the one who comes for it is another each time round */
		long vehicles[MAXIMUM_VEHICLES], count = find_vehicles(vehicles), players = session()->player_count;
		for (long k = 0; k < count && players > 1; k++)
		{
			long vehicle = vehicles[(board_turn + k) % count], driver, other;
			object = object_data(vehicle);
			driver_seat = board_seat_of(object, true);
			long seat = board_seat_of(object, false);
			real place[3];
			if (driver_seat == NONE || seat == NONE || ((const real *)(object + 0x7c))[2] < SEAT_UPRIGHT || !board_place(vehicle, seat, place) ||
				(driver = board_player(board_turn % players, NONE)) == NONE ||
				(other = board_player((board_turn + 1 + board_turn / players) % players, driver)) == NONE ||
				!board_puts(driver, vehicle, driver_seat))
				continue;
			board_plan.vehicle = vehicle;
			board_plan.driver = driver;
			board_plan.other = other;
			board_next(1);
			break;
		}
		board_turn++;
		if (!board_plan.step)
			board_next(0);
	}
	else if (board_plan.step == 1 && board_rider(board_plan.vehicle, driver_seat) == board_plan.driver)
	{
		board_seated++;
		board_next(2);
	}
	else if (board_plan.step == 2 && since >= BOARD_DRIVES)
	{
		if (board_puts_other())
		{
			board_tries++;
			board_moving[0] += board_plan.speed > 0.3f;
			board_limit = *(const real *)(seat_definition(object, board_seat_of(object, false)) + 0xa4);
			board_plan.seat = NONE;
			board_plan.too_fast = false;
			board_next(3);
		}
		else
			board_next(0);
	}
	else if (board_plan.step == 3)
	{
		real along[2];
		board_plan.too_fast = board_plan.too_fast || (board_plan.seat == NONE && board_speed(board_plan.vehicle, along) > board_limit);
		long parent = NONE, unit = player_unit(board_plan.other, &parent);
		long sits = unit != NONE && parent == board_plan.vehicle ? *(const short *)(object_data(unit) + 0x1fc) : NONE;
		if (sits != NONE && sits != driver_seat && board_plan.seat == NONE)
		{
			real speed = board_speed(board_plan.vehicle, along);
			board_plan.seat = sits;
			board_boarded++;
			if (board_plan.speed > 0.3f)
			{
				board_speeds[0] = board_moving[1] && board_speeds[0] < speed ? board_speeds[0] : speed;
				board_speeds[1] = board_speeds[1] > speed ? board_speeds[1] : speed;
				board_moving[1]++;
			}
		}
		bool takes = board_plan.seat != NONE && (*(const dword *)seat_definition(object, board_plan.seat) >> 13 & 1);
		bool out = board_rider(board_plan.vehicle, driver_seat) != board_plan.driver;
		if (board_plan.seat != NONE && out && (takes ? sits == driver_seat : sits == NONE))
		{
			s_network_session_player *players = (s_network_session_player *)voice_get_players();
			long host_member = voice_get_member_index();
			(takes ? board_taken : board_thrown)++;
			board_between[players[board_plan.other].member_index == host_member ? 0 : players[board_plan.driver].member_index == host_member ? 1 : 2]++;
			board_next(0);
			board_plan.rest += takes ? BOARD_LEAVES : 0;
		}
		else if (since > BOARD_WAITS)
		{
			const byte *seat = seat_definition(object, board_seat_of(object, false));
			printf("%sthe vehicle %lx, at a speed of %.1f (its seat takes %.1f): player %ld %s\n", who, (unsigned long)*(long *)(object + 0xd4),
				board_plan.speed, seat ? *(const real *)(seat + 0xa4) : 0.0f, board_plan.other,
				board_plan.seat != NONE ? "got on, and it did not end as the seat has it" : board_plan.too_fast ? "did not get on, it went too fast" : "did not get on");
			if (board_plan.seat == NONE && board_plan.too_fast)
			{
				board_tries--;
				board_moving[0]--;
				board_moving[2]++;
			}
			board_next(0);
		}
	}
	else if (board_plan.step == 1 && since > BOARD_ASKS + 1000)
	{
		printf("%sthe vehicle %lx: player %ld did not get to drive it\n", who, (unsigned long)*(long *)(object + 0xd4), board_plan.driver);
		board_next(0);
	}
}

/* every copy: who sits where */
static void board_frame(void)
{
	if (!board_asked)
		return;
	if (leads())
		board_host_frame();
	board_seen_until = port_link_test_shared_milliseconds();
	for (long i = 0; i < PLAYERS; i++)
	{
		long parent = NONE, unit = player_unit(i, &parent), value = NONE;
		byte *vehicle = unit != NONE && parent != NONE ? object_data(parent) : NULL;
		if (vehicle)
			value = (*(long *)(vehicle + 0xd4) & 0xffff) * 64 + *(const short *)(object_data(unit) + 0x1fc);
		if ((board_known && board_was[i] == value) || board_note_count >= BOARD_NOTES)
			continue;
		board_was[i] = value;
		board_notes[board_note_count].clock = board_seen_until;
		board_notes[board_note_count].player = i;
		board_notes[board_note_count++].value = value;
	}
	long vehicles[MAXIMUM_VEHICLES], count = find_vehicles(vehicles);
	for (long k = 0; k < count; k++)
	{
		const byte *object = object_data(vehicles[k]);
		long shared = *(const long *)(object + 0xd4), slot = shared & (BOARD_SHARED - 1);
		real up = *(const real *)(object + 0x84);
		/* between the two it is on its way */
		signed char lies = up < -0.3f ? 2 : up > 0.5f ? 1 : board_roof[slot];
		if (shared == NONE || !lies || lies == board_roof[slot] || board_note_count >= BOARD_NOTES)
			continue;
		board_roof[slot] = lies;
		board_notes[board_note_count].clock = board_seen_until;
		board_notes[board_note_count].player = BOARD_VEHICLE + slot;
		board_notes[board_note_count++].value = lies - 1;
	}
	board_known = true;
}

static void board_ends(const char *directory)
{
	if (!board_asked)
		return;
	static char text[(BOARD_NOTES + 1) * 40];
	int at = 0;
	for (long i = 0; i < board_note_count; i++)
		at += sprintf(text + at, "%u 0 %ld %ld\n", board_notes[i].clock, board_notes[i].player, board_notes[i].value);
	at += sprintf(text + at, "%u 0 -1 0\n", board_seen_until);
	char file[1024];
	path(file, directory, house_file("rides"));
	check(board_note_count < BOARD_NOTES && port_link_test_write(file, text, at) == 0, "and who sat where is written");
	if (leads())
	{
		printf("%svehicles: a player drove %ld times; another went for it %ld times, got on %ld times, then drove it itself %ld times and threw the driver out "
			"and jumped off %ld times: %ld by the host's player, %ld to it, %ld between clients\n", who, board_seated, board_tries, board_boarded, board_taken,
			board_thrown, board_between[0], board_between[1], board_between[2]);
		check(board_boarded > 0 && board_boarded * 3 >= board_tries * 2, "a player gets at one who drives a vehicle, two times of three at least");
		check(board_taken + board_thrown >= board_boarded - 1, "and each time it ends as the seat has it, but for one at the very end");
		printf("%svehicles that drove on: %ld tries, %ld got on, at a speed of %.1f to %.1f (the seat takes %.1f), and it went too fast %ld times; laid on their roofs: %ld, turned over %ld times, %ld by "
			"the host's player, %ld by a client's\n", who, board_moving[0], board_moving[1], board_speeds[0], board_speeds[1], board_limit, board_moving[2], board_roofs[0], board_roofs[1],
			board_roofs[2], board_roofs[3]);
		check(board_roofs[1] > 0 && board_roofs[1] * 3 >= board_roofs[0] * 2, "a player turns a vehicle over, two times of three at least");
	}
	printf("%sthis copy's players asked %ld times to turn a vehicle over\n", who, board_turned);
	board_tries = board_seated = board_boarded = board_taken = board_thrown = board_note_count = 0;
	memset(board_between, 0, sizeof(board_between));
	memset(board_moving, 0, sizeof(board_moving));
	memset(board_roofs, 0, sizeof(board_roofs));
	memset(board_roof, 0, sizeof(board_roof));
	board_speeds[0] = board_speeds[1] = 0.0f;
	board_turned = 0;
	memset(&board_plan, 0, sizeof(board_plan));
	board_known = false;
}
