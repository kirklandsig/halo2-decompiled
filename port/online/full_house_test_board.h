/* port: The full house tests vehicle boarding and flipping (PORT_TEST_BOARD 1).
   The aim, controller and timer helpers below also serve the other full house
   tests. full_house_test.cpp and full_house_plans_test.cpp include this file.

   Start at board_frame. It calls board_host_frame to advance the host's
   plan and records changes on every copy. board_pad controls each local
   player. board_ends writes the records and checks the results. The driving
   test also uses the seat helpers and the records.

   Some of a vehicle's seats are only for who attacks the rider of another seat
   (vehicle_boarding_seats.cpp). The host picks an upright vehicle and
   puts a player of one machine at the entry marker of its driver's seat. That
   player's copy turns to the marker and holds X. Once it drives, the host puts a
   player of another machine at the marker of the seat that attacks the driver's,
   and that copy does the same. The rest is the game's: a client asks the host for
   the seat (simulation_event_request_vehicle_entry), and the driver is thrown out.
   The attacker drives then, or it jumps off, as its seat has it
   (unit_action_complete_boarding_transfer, 0xeb270). Who drives gets out with X
   some seconds later. Nobody shoots meanwhile.

   On each copy the first player to get in drives on. Players then alternate
   between staying still and driving on. A moving driver pushes the stick once
   a second. The host puts the attacker beside the vehicle's predicted path.
   X takes the seat only when the relative speed of the attacker and vehicle
   is within the seat's limit (vehicle_seat_accepts_approach 0xc9040).

   Every third time the host lays a free vehicle on its roof instead and puts a
   player beside it, whose X turns it over (player_interaction_flip_vehicle
   0x151c10; a client asks the host, simulation_event_request_vehicle_flip
   0xa90e0). At PORT_TEST_BOARD 2 it does nothing else.

   Every copy writes down who sits where, each time it changes, and the script
   lays the lists side by side. The file is DIR/NAME-rides for the first game
   and DIR/NAME-rides-2 for the second, and so on. It has four numbers a line: the clock
   that all copies share, 0, whom it is about, and the news. For a player that is
   -1, or the low 16 bits of its vehicle's shared number times 64 plus the seat; for
   a vehicle (BOARD_VEHICLE and its place in the copies' table) it is 1 while it
   lies on its roof. The last line has -1 in the third place. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_BOARD_H
#define PORT_ONLINE_FULL_HOUSE_TEST_BOARD_H

#include "full_house_test_pad.h"
#include "player_interaction.h"	/* what X does: e_interaction_kind */
#include "units.h"
#include "unit_object_type.h"	/* the bits of a seat's flags */

bool vehicle_is_overturned(long object_index);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear, vector3f const *angular);

static const real EYES = 0.62f;			/* estimated eye height of a standing player */
static const real MIN_AIM_LENGTH = 0.05f;

/* Aim from the player's eyes at the target's chest, before any weapon-specific adjustment. */
static inline vector3f aim_at_chest(const real *at, const real *there, real eye_height)
{
	vector3f along = {{there[0] - at[0], there[1] - at[1], there[2] + FIRE_AIM - at[2] - eye_height}};
	return along;
}

/* Scale the direction to unit length and optionally return its original length.
   Return false without changing either output if the direction is too short to use. */
static inline bool normalize_aim(vector3f &along, real *distance = NULL)
{
	real length = sqrtf(along.i * along.i + along.j * along.j + along.k * along.k);
	if (length < MIN_AIM_LENGTH)
		return false;
	if (distance)
		*distance = length;
	along.i /= length;
	along.j /= length;
	along.k /= length;
	return true;
}

/* Return the player slot for a local user, or NONE if unassigned.
   The game's interaction search also needs the full player reference. */
static long house_local_player(long local, long *reference = NULL)
{
	long player = g_local_player_assignments ? g_local_player_assignments->players_by_user[local] : NONE;
	if (reference)
		*reference = player;
	return player == NONE ? NONE : player & (PLAYERS - 1);
}

/* Centre both sticks and release the analog buttons. Digital buttons stay as they are. */
static void reset_analog_controls(s_pad_state *pad)
{
	pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
	memset(pad->analog, 0, sizeof(pad->analog));
}

/* Return a start time for a timer. It is never zero, since zero means that the
   timer is inactive. The result is now or one millisecond before it, so the
   initial elapsed time is zero or one even when the unsigned clock wraps. */
static unsigned int marked(unsigned int now)
{
	return (now - 1) | 1;
}

enum
{
	/* milliseconds */
	BOARD_EXIT_CYCLE_MS = 1500,
	BOARD_EXIT_PRESS_MS = 700,
	BOARD_OFFER_INTERVAL_MS = 2000,
	BOARD_ASKS = 4500,	/* who was put at a vehicle holds X for so long at most */
	BOARD_DRIVES = 1500,	/* delay from the driver taking the wheel to placing the attacker */
	BOARD_WAITS = 7000,	/* time allowed for the attacker to board and displace the driver */
	BOARD_LEAVES = 3000,	/* extra time before a driver tries to get out */
	BOARD_RESTS = 2500,
	BOARD_PUSH_CYCLE_MS = 1000,
	BOARD_PUSH = 450,	/* of each second a driver who drives on pushes the stick for so long */
	BOARD_ROOF = 1500,	/* so long after a vehicle was laid on its roof a player is put there, */
	BOARD_FLIP_MS = 7000,	/* and has so long to turn it over: the game turns it for two seconds at most, and it can fall back */
	BOARD_DRIVER_GRACE_MS = 1000,	/* extra time for the host to see the driver get in */
	BOARD_ROOF_INTERVAL = 3,	/* every third trial in the mixed test */
	BOARD_SHARED = 1024,	/* the places of board_roof: the low ten bits of a vehicle's shared number pick one */
	BOARD_VEHICLE = 100,	/* the keys of the vehicles in the list begin here */
	BOARD_SEAT_STRIDE = 64,	/* the low six bits of a rider's value hold the seat */
	BOARD_NOTES = 8000,
	BOARD_BYTES_PER_LINE = 40
};

static const real BOARD_SEARCH_RADIUS = 4.0f;
static const real BOARD_MOVING_SPEED = 0.3f;
static const real BOARD_CLEAR = 0.85f;	/* at least so far from a vehicle's middle a player stands beside it */
static const real BOARD_HOST_STEP = 3.0f;	/* a longer step on foot in one frame signals a move by the host */
static const real BOARD_SEAT_LINE_HEIGHT = 0.4f;	/* estimated height of the standing player's centre of mass */
static const real BOARD_FLIP_DISTANCE_UNKNOWN = 1000.0f;	/* before the player comes into view */
static const real BOARD_NO_MARKER = 100.0f;	/* distance reported when no seat marker qualifies */
/* Extra reach beyond the two bounding spheres. The host places the player a little closer than the game requires. */
static const real BOARD_GAME_REACH_MARGIN = 0.2f;
static const real BOARD_PLACEMENT_MARGIN = 0.1f;
static bool board_asked;		/* PORT_TEST_BOARD */
static bool board_roofs_only;		/* at 2: nothing but vehicles on their roofs */
static struct { unsigned int clock; long key; long value; } board_notes[BOARD_NOTES];
static long board_note_count;
static long board_was[PLAYERS];		/* what was written down last of each player, */
static bool board_known;		/* once each has a line */
enum { BOARD_ON_WHEELS = 1, BOARD_ON_ROOF = 2 };
static signed char board_roof[BOARD_SHARED];	/* zero until the vehicle is clearly upright or overturned */
static unsigned int board_seen_until;	/* the shared clock when this copy last looked */

/* Return the vehicle's replication index, or NONE if it has no simulation entity.
   An assigned index identifies the same vehicle on every copy. */
static long board_number(const byte *object)
{
	return ((const s_object_common_datum *)object)->replication_entity_index;
}

/* the seat that a unit rides in */
static short board_seat_under(long unit)
{
	return unit_data(unit)->parent_seat_index;
}

/* Return the driver's seat if driver is true, or else the first boarding seat
   that targets it. Return NONE if the vehicle has no such seat. */
static long board_seat_of(const byte *object, bool driver)
{
	long count = vehicle_seats(object), drives = NONE;
	for (long k = 0; k < count && drives == NONE; k++)
		if (seat_definition(object, k)->flag_bits >> _seat_steer_bit & 1)
			drives = k;
	if (driver)
		return drives;
	for (long k = 0; k < count && drives != NONE; k++)
	{
		const s_unit_seat_definition *seat = seat_definition(object, k);
		if ((seat->flag_bits >> _seat_boarding_bit & 1) && seat->boarding_target_seat == drives)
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
		if (unit != NONE && parent == vehicle && board_seat_under(unit) == seat)
			return i;
	}
	return NONE;
}

/* True for an upright vehicle with a driver's seat and no riders. */
static bool board_vehicle_is_free(long vehicle, const byte *object)
{
	if (!object || vehicle_is_overturned(vehicle) || board_seat_of(object, true) == NONE)
		return false;
	for (long seat = 0; seat < vehicle_seats(object); seat++)
		if (board_rider(vehicle, seat) != NONE)
			return false;
	return true;
}

/* Find the places where a player can enter this seat, returning zero for a missing seat. */
static short board_entry_markers(long vehicle, const s_unit_seat_definition *seat, s_object_marker *markers)
{
	return seat ? object_find_markers(vehicle, seat->entry_marker_name, markers, SEAT_ENTRY_MARKERS, false) : 0;
}

/* Find the ground height near z and write it to place[2]. Return true if
   there is ground and it lies outside any region that kills a player (a kill volume). */
static bool board_safe_ground(real *place, real z)
{
	return ground_at(place[0], place[1], z, &place[2]) && kill_volume_at(place) == NONE;
}

/* Find a place on the ground from which a player who looks at an entry marker of
   the seat can get in (evaluate_seat_marker). The line from there to the
   vehicle's middle must be clear too. Return true and write the place to place,
   or return false if none fits. */
static bool board_place(long vehicle, long seat_index, real *place)
{
	byte *object = object_data(vehicle);
	const s_unit_seat_definition *seat = object ? seat_definition(object, seat_index) : NULL;
	s_object_marker markers[SEAT_ENTRY_MARKERS];
	short found = board_entry_markers(vehicle, seat, markers);
	point3f middle;
	object_get_world_position(vehicle, &middle);
	enum { DIRECTIONS = 8, DISTANCES = 3 };
	static const double angle_step = 0.2617994;	/* 15 degrees in radians */
	static const int turns[DIRECTIONS] = {0, 1, -1, 2, -2, 3, -3, 4};
	static const real fractions[DISTANCES] = {0.6f, 0.8f, 0.4f};
	for (short m = 0; m < found; m++)
		for (long k = 0; k < DIRECTIONS * DISTANCES; k++)
		{
			const vector3f &out = markers[m].matrix.forward;
			const point3f &at = markers[m].matrix.position;
			double angle = atan2((double)out.j, (double)out.i) + turns[k % DIRECTIONS] * angle_step;
			real apart = seat->entry_distance * fractions[k / DIRECTIONS];
			place[0] = at.x + apart * (real)cos(angle);
			place[1] = at.y + apart * (real)sin(angle);
			/* a marker can lie in the vehicle's middle: who is put into its body is pushed away */
			real clear = sqrtf((place[0] - middle.x) * (place[0] - middle.x) + (place[1] - middle.y) * (place[1] - middle.y));
			if (clear < BOARD_CLEAR || !board_safe_ground(place, at.z))
				continue;
			real eye[3] = {place[0], place[1], place[2] + EYES};
			vector3f way = {{at.x - eye[0], at.y - eye[1], at.z - eye[2]}};
			if (!normalize_aim(way))
				continue;
			s_seat_marker_test test;
			evaluate_seat_marker(seat, seat_index, &markers[m], eye, way.n, &test);
			if (test.failed)
				continue;
			/* Approximate the line between centres of mass that vehicle_seat_can_take_unit checks. */
			point3f from;
			vector3f along;
			from.x = place[0];
			from.y = place[1];
			from.z = place[2] + BOARD_SEAT_LINE_HEIGHT;
			along.i = middle.x - from.x;
			along.j = middle.y - from.y;
			along.k = middle.z - from.z;
			s_ray_hit what;
			if (!collision_ray(SEAT_LINE_RAY, &from, &along, vehicle, NONE, NULL, &what))
				return true;
		}
	return false;
}

/* Return the distance between the centers of the unit's and vehicle's
   bounding spheres. Write the distance limit for turning the vehicle
   upright to *reach. The game uses these centers for the check
   (player_interaction_consider_vehicle 0x151430). */
static real board_reach(long unit, long vehicle, real *reach)
{
	const s_unit_record *a = unit_data(unit), *b = unit_data(vehicle);
	*reach = a->bounds_radius + b->bounds_radius + BOARD_GAME_REACH_MARGIN;
	return separation(a->bounds_center.n, b->bounds_center.n);
}

/* Of the vehicles within BOARD_SEARCH_RADIUS, return the nearest overturned one within flip reach.
   This checks distance only for flip eligibility. If there is none, return the nearest upright one, or NONE.
   Of two of a kind that are equally near, take the first. */
static long board_nearest(long unit, const real *at)
{
	long vehicles[MAXIMUM_VEHICLES], count = find_vehicles(vehicles), best = NONE;
	bool best_on_roof = false;
	real nearest = BOARD_SEARCH_RADIUS;
	for (long k = 0; k < count; k++)
	{
		point3f middle;
		object_get_world_position(vehicles[k], &middle);
		real apart = separation(at, middle.n);
		bool roof = vehicle_is_overturned(vehicles[k]);
		if (apart >= BOARD_SEARCH_RADIUS)
			continue;
		if (roof)
		{
			real reach;
			real distance = board_reach(unit, vehicles[k], &reach);
			if (distance >= reach)
				continue;
		}
		if (!roof && best_on_roof)
			continue;
		if (roof == best_on_roof && apart >= nearest)
			continue;
		best_on_roof = roof;
		nearest = apart;
		best = vehicles[k];
	}
	return best;
}

/* what X would do for a player now (e_interaction_kind) */
static short board_offers(long player)
{
	s_player_action_target offer;
	memset(&offer, 0, sizeof(offer));
	player_find_interaction_target(player, &offer);
	return offer.reference.kind;
}

/* Return true while X should be down: for 0.6 of each 0.9 seconds. asks is how
   many milliseconds the player has been asking. */
static bool board_presses(unsigned int asks)
{
	return seat_try_presses_x(asks % VARIED_TRY);
}

static long board_flip_offers;	/* offers to turn a vehicle over while this copy's players try, counted at most once in two seconds */

/* Press X to turn a vehicle upright. Count offers even after X is released
   for the rest of the cycle, at most once every two seconds. */
static void board_flips_vehicle(long player, unsigned int asks, s_pad_state *pad)
{
	if (board_presses(asks))
		pad->analog[PAD_USE] = 255;
	static unsigned int counted;
	unsigned int now = port_link_test_milliseconds();
	if (board_offers(player) == _interaction_flip_vehicle && asks % VARIED_TRY >= VARIED_TRY_PRESS &&
		now - counted > BOARD_OFFER_INTERVAL_MS)
	{
		counted = now;
		board_flip_offers++;
	}
}

/* Aim at the nearest entry marker less than 100 units away whose direction can be normalized.
   Press X when board_presses calls for it. The aim ignores the game's reach and angle checks.
   Return the interaction the game offers after its own checks (board_offers).
   Write the distance from the player's eyes to *marker, or 100 if no
   marker qualifies. */
static short board_takes_seat(long local, long player, long unit, long vehicle, const s_unit_seat_definition *seat,
	unsigned int asks, s_pad_state *pad, real *marker)
{
	s_object_marker markers[SEAT_ENTRY_MARKERS];
	short found = board_entry_markers(vehicle, seat, markers);
	point3f eye;
	unit_get_eye_position(unit, &eye);
	vector3f along = {{1.0f, 0.0f, 0.0f}};
	real nearest = BOARD_NO_MARKER;
	for (short m = 0; m < found; m++)
	{
		vector3f way;
		way.i = markers[m].matrix.position.x - eye.x;
		way.j = markers[m].matrix.position.y - eye.y;
		way.k = markers[m].matrix.position.z - eye.z;
		real length;
		if (!normalize_aim(way, &length) || length >= nearest)
			continue;
		nearest = length;
		along = way;
	}
	if (nearest < BOARD_NO_MARKER)
		player_control_point_view(local, &along);
	*marker = nearest;
	if (board_presses(asks))
		pad->analog[PAD_USE] = 255;
	return board_offers(player);
}

/* ---- the gamepad of who was put at a vehicle ---- */

struct s_board_local
{
	real at[3];			/* position in the last frame on foot */
	bool known;			/* the player was on foot last frame */
	unsigned int asking_since;	/* start of the X attempts, or 0 when idle */
	unsigned int seated_since;	/* start of the ride in any seat, or 0 on foot */
	bool goes_on;			/* whether to drive on during this ride */
	short offered;			/* the game's last offer (board_offers) */
	real marker;			/* distance to the seat marker then */
};
static s_board_local board_local[k_local_player_limit];
static bool board_goes_on = true;	/* this copy's next player to get in drives on */

/* Return the local player's living unit and its position and vehicle, or NONE if unavailable. */
static long board_local_unit(long local, long *player, long *parent, real *at)
{
	long slot = house_local_player(local, player);
	long unit = slot == NONE ? NONE : player_unit(slot, parent);
	if (unit == NONE || !player_unit_position(slot, at) || !voice_player_is_alive(slot))
		return NONE;
	return unit;
}

/* Alternate moving and stationary rides on this copy, then press X to leave the seat. */
static void board_seated_pad(s_board_local &rider, unsigned int now, s_pad_state *pad)
{
	rider.known = false;
	rider.asking_since = 0;
	if (!rider.seated_since)
	{
		rider.seated_since = marked(now);
		rider.goes_on = board_goes_on;
		board_goes_on = !board_goes_on;
	}
	reset_analog_controls(pad);
	unsigned int since = now - rider.seated_since;
	if (rider.goes_on && since < BOARD_DRIVES + BOARD_WAITS && since % BOARD_PUSH_CYCLE_MS < BOARD_PUSH)
	{
		pad->left_y = 32767;
		pad->right_x = 3000;		/* and round, to stay on the map */
	}
	if (since > BOARD_DRIVES + BOARD_WAITS + BOARD_LEAVES && since % BOARD_EXIT_CYCLE_MS < BOARD_EXIT_PRESS_MS)
		pad->analog[PAD_USE] = 255;
}

/* Set one local player's gamepad for this frame. In a vehicle the player sits
   still or drives on, and gets out after a while. On foot it asks with X for a
   seat in the nearest vehicle, for at most BOARD_ASKS milliseconds after the host
   put it there. It tries to turn over a vehicle that lies on its roof beside it.
   Each attempt lasts at most BOARD_FLIP_MS. It tries again if the vehicle stays
   overturned within reach. At other times it moves as before. It never shoots, strikes
   or throws. Without PORT_TEST_BOARD this changes nothing. */
static void board_pad(long local, s_pad_state *pad)
{
	if (!board_asked)
		return;
	s_board_local &rider = board_local[local];
	unsigned int now = port_link_test_milliseconds();
	pad->analog[PAD_BLOW] = pad->analog[PAD_GRENADE] = pad->analog[PAD_FIRE] = 0;
	long player, parent = NONE;
	real at[3];
	long unit = board_local_unit(local, &player, &parent, at);
	if (unit == NONE)
	{
		rider.known = false;
		rider.asking_since = rider.seated_since = 0;
		return;
	}
	if (parent != NONE)
	{
		board_seated_pad(rider, now, pad);
		return;
	}
	rider.seated_since = 0;
	if (rider.known && separation(at, rider.at) > BOARD_HOST_STEP)
		rider.asking_since = marked(now);
	rider.known = true;
	memcpy(rider.at, at, sizeof(at));
	long best = board_nearest(unit, at);
	bool roof = best != NONE && vehicle_is_overturned(best);
	/* and who stands beside one on its roof turns it over, put there or not */
	if (roof && !rider.asking_since)
		rider.asking_since = marked(now);
	unsigned int asks = now - rider.asking_since;
	if (!rider.asking_since || asks > (unsigned int)(roof ? BOARD_FLIP_MS : BOARD_ASKS))
	{
		if (rider.asking_since && !roof)
			printf("%splayer %ld got no seat: the game's own search offered it %d (4 to 6 are seats), the marker was %.2f from its eyes\n", who,
				player & (PLAYERS - 1), rider.offered, rider.marker);
		rider.asking_since = 0;
		return;
	}
	byte *object = object_data(best);
	reset_analog_controls(pad);
	if (!object)
		return;
	if (roof)
	{
		board_flips_vehicle(player, asks, pad);
		return;
	}
	long driver = board_seat_of(object, true);
	const s_unit_seat_definition *seat = seat_definition(object, board_rider(best, driver) == NONE ? driver : board_seat_of(object, false));
	rider.offered = board_takes_seat(local, player, unit, best, seat, asks, pad, &rider.marker);
}

/* ---- the host: a vehicle, its driver, and who takes it ---- */

enum
{
	PLAN_RESTS,
	PLAN_SEATS,			/* waits for the driver to sit, */
	PLAN_DRIVES,			/* lets it drive, */
	PLAN_BOARDS,			/* and waits for the attacker to board */
	PLAN_FALLS,			/* a vehicle comes to lie on its roof, */
	PLAN_FLIPS			/* and waits for who turns it over */
};

static struct
{
	int step;
	unsigned int since;
	unsigned int rest;		/* the rest between tries lasts so long */
	long vehicle;
	long driver;
	long attacker_or_flipper;
	long seat;			/* where the attacker got on, or NONE */
	real speed;			/* vehicle speed when the host placed the attacker */
	bool too_fast;			/* vehicle exceeded the seat's speed limit before boarding */
	long flips;			/* how many times the game started a flip */
	bool flipping;
	real nearest;			/* closest distance between the flipper and vehicle */
	real reach;			/* allowed distance at that point */
} board_plan;
/* Counts for the report. seated counts drivers who take the wheel. tries counts
   attackers the host places beside a vehicle. A timeout removes a try only if
   the attacker never gets on and the vehicle exceeds the seat's speed limit.
   boarded counts attackers who get on. taken counts those who then drive.
   thrown counts times the driver is thrown out and the attacker jumps off. */
static struct
{
	long tries, seated, boarded, taken, thrown;
	struct { long by_host, against_host, between_clients; } boarding;
	struct { long tries, boarded, too_fast; real slowest, fastest; } moving;
	struct { long placed, flipped, by_host, by_client, fell_back; } roofs;
} board_counts;
static real board_limit;		/* maximum relative speed allowed by the boarding seat */
static long board_turn;			/* whose turn it is to be driven, and to drive */
/* Trial attempts, including failed searches. Every third attempt in the mixed test is a roof trial. */
static long board_rounds;

/* Return true if the host found an entry point for this seat and moved the player there. */
static bool board_puts(long player, long vehicle, long seat)
{
	real place[3];
	return board_place(vehicle, seat, place) && objective_put(player, place);
}

/* Return the first player from turn on, going round, who lives and is on foot, so
   that the host can move it. It is on another machine than the player
   different_machine_from, or on any machine if that is NONE. Return NONE if
   nobody fits. */
static long board_player(long turn, long different_machine_from)
{
	for (long k = 0; k < PLAYERS; k++)
	{
		long player = (turn + k) % PLAYERS, parent = NONE;
		if (player_unit(player, &parent) == NONE || parent != NONE || !voice_player_is_alive(player))
			continue;
		if (different_machine_from == NONE || session()->players[player].member_index != session()->players[different_machine_from].member_index)
			return player;
	}
	return NONE;
}

/* Return the vehicle's horizontal speed and optionally write its horizontal velocity to along. */
static real board_speed(long vehicle, real *along = NULL)
{
	vector3f linear, angular;
	object_root_read_velocities(vehicle, &linear, &angular);
	if (along)
	{
		along[0] = linear.i;
		along[1] = linear.j;
	}
	return sqrtf(linear.i * linear.i + linear.j * linear.j);
}

/* Place the attacker beside the boarding seat, predicting half a second of travel for a moving vehicle. */
static bool board_puts_attacker(void)
{
	byte *object = object_data(board_plan.vehicle);
	real place[3], along[2];
	board_plan.speed = board_speed(board_plan.vehicle, along);
	if (!board_place(board_plan.vehicle, board_seat_of(object, false), place))
		return false;
	if (board_plan.speed > BOARD_MOVING_SPEED)
	{
		place[0] += along[0] * 0.5f;
		place[1] += along[1] * 0.5f;
		if (!board_safe_ground(place, place[2]))
			return false;
	}
	return objective_put(board_plan.attacker_or_flipper, place);
}

/* Return the number of roof trials so far. Callers use it to choose the
   starting vehicle, player and side for this trial. In the mixed test
   board_turn advances twice between roof trials and would skip every
   other vehicle. */
static long board_roof_turn(void)
{
	return board_roofs_only ? board_rounds : board_rounds / BOARD_ROOF_INTERVAL;
}

/* Turns an empty upright vehicle upside down and returns its object number,
   or NONE if no vehicle qualifies. It lifts the vehicle 0.8 units above
   its current position and gives it a downward push. */
static long board_overturn(void)
{
	long vehicles[MAXIMUM_VEHICLES], count = find_vehicles(vehicles);
	for (long k = 0; k < count; k++)
	{
		long vehicle = vehicles[(board_roof_turn() + k) % count];
		byte *object = object_data(vehicle);
		if (!board_vehicle_is_free(vehicle, object))
			continue;
		point3f place;
		vector3f down = {{0.0f, 0.0f, -1.0f}}, forward = ((const s_unit_record *)object)->forward;
		object_get_world_position(vehicle, &place);
		place.z += 0.8f;
		real across = sqrtf(forward.i * forward.i + forward.j * forward.j);
		if (across < 0.5f)
			continue;
		forward.i /= across;
		forward.j /= across;
		forward.k = 0.0f;
		object_set_position_and_axes(vehicle, &place, &forward, &down, NULL, false);
		vector3f push = {{0.0f, 0.0f, -0.5f}};
		object_change_velocities_and_wake(vehicle, &push, NULL);
		return vehicle;
	}
	return NONE;
}

/* Find a spot on the ground beside the vehicle where the unit can reach it
   to turn it over (board_reach). Check the height too, since the ground may
   be on a ledge above the vehicle. Return true and write the spot to place
   if one fits. Otherwise return false. */
static bool board_beside(long unit, long vehicle, real *place)
{
	enum { DIRECTIONS = 16, DISTANCES = 2 };
	static const double angle_step = 0.3926991;	/* 22.5 degrees in radians */
	static const real distances[DISTANCES] = {1.1f, 0.9f};
	const s_unit_record *player = unit_data(unit), *car = unit_data(vehicle);
	const real *middle = car->bounds_center.n;
	real height = player->bounds_center.z - player->position.z;
	for (long k = 0; k < DIRECTIONS * DISTANCES; k++)
	{
		double angle = (double)((board_roof_turn() * 3 + k) % DIRECTIONS) * angle_step;
		real apart = distances[k / DIRECTIONS];
		place[0] = middle[0] + apart * (real)cos(angle);
		place[1] = middle[1] + apart * (real)sin(angle);
		if (!board_safe_ground(place, middle[2]))
			continue;
		real there[3] = {place[0], place[1], place[2] + height};
		if (separation(there, middle) < player->bounds_radius + car->bounds_radius + BOARD_PLACEMENT_MARGIN)
			return true;
	}
	return false;
}

/* Counts each time the game starts to turn the vehicle upright. Keeps the
   player's closest distance and the reach allowed at that point.
   vehicle_update_flip_recovery (0xef870) updates the flipping flag. */
static void board_watch_flip(const byte *object)
{
	bool flipping = (((const s_vehicle_record *)object)->driving_flags & k_vehicle_flipping) != 0;
	board_plan.flips += flipping && !board_plan.flipping;
	board_plan.flipping = flipping;
	long unit = player_unit(board_plan.attacker_or_flipper, NULL);
	real reach = 0.0f, apart = unit == NONE ? BOARD_FLIP_DISTANCE_UNKNOWN : board_reach(unit, board_plan.vehicle, &reach);
	if (apart < board_plan.nearest)
	{
		board_plan.nearest = apart;
		board_plan.reach = reach;
	}
}

/* Start the next step now with the usual rest between trials. */
static void board_next(int step)
{
	board_plan.step = step;
	board_plan.since = port_link_test_milliseconds();
	board_plan.rest = BOARD_RESTS;
}

/* Start a roof trial if an empty vehicle is available. */
static void board_lays_one(void)
{
	board_rounds++;
	board_plan.vehicle = board_overturn();
	if (board_plan.vehicle != NONE)
		board_next(PLAN_FALLS);
}

/* Put a player within reach of the overturned vehicle, or end the trial if that fails. */
static void board_sends_flipper(void)
{
	real place[3];
	long flipper = board_player(board_roof_turn() % session()->player_count, NONE);
	board_plan.attacker_or_flipper = flipper;
	bool put = vehicle_is_overturned(board_plan.vehicle) && flipper != NONE &&
		board_beside(player_unit(flipper, NULL), board_plan.vehicle, place) && objective_put(flipper, place);
	board_counts.roofs.placed += put;
	board_plan.flips = 0;
	board_plan.flipping = false;
	board_plan.nearest = BOARD_FLIP_DISTANCE_UNKNOWN;
	board_next(put ? PLAN_FLIPS : PLAN_RESTS);
}

/* Count a successful flip or report the closest approach when the trial times out. */
static void board_waits_for_flip(const byte *object, unsigned int since)
{
	const s_network_session_player *players = (const s_network_session_player *)voice_get_players();
	board_watch_flip(object);
	if (!vehicle_is_overturned(board_plan.vehicle))
	{
		board_counts.roofs.flipped++;
		board_counts.roofs.fell_back += board_plan.flips > 1;
		if (players[board_plan.attacker_or_flipper].member_index == voice_get_host_member())
			board_counts.roofs.by_host++;
		else
			board_counts.roofs.by_client++;
		board_next(PLAN_RESTS);
	}
	else if (since > BOARD_FLIP_MS)
	{
		printf("%sthe vehicle %lx: player %ld did not turn it over: the game began to %ld times, and the player came to %.2f of the %.2f it may be away\n",
			who, (unsigned long)board_number(object), board_plan.attacker_or_flipper, board_plan.flips, board_plan.nearest, board_plan.reach);
		board_next(PLAN_RESTS);
	}
}

/* picks a vehicle, a driver and an attacker and puts the driver beside the
   driver's seat. Players take turns driving, and the search for the attacker
   starts one player farther on each time round */
static void board_seats_a_driver(void)
{
	long vehicles[MAXIMUM_VEHICLES], count = find_vehicles(vehicles), players = session()->player_count;
	board_rounds++;
	board_next(PLAN_RESTS);
	for (long k = 0; k < count && players > 1; k++)
	{
		long vehicle = vehicles[(board_turn + k) % count];
		byte *object = object_data(vehicle);
		long driver_seat = board_seat_of(object, true), seat = board_seat_of(object, false);
		real place[3];
		if (driver_seat == NONE || seat == NONE)
			continue;
		if (((const s_unit_record *)object)->up.k < SEAT_UPRIGHT)
			continue;
		if (!board_place(vehicle, seat, place))
			continue;
		long driver = board_player(board_turn % players, NONE);
		if (driver == NONE)
			continue;
		long attacker = board_player((board_turn + 1 + board_turn / players) % players, driver);
		if (attacker == NONE)
			continue;
		if (!board_puts(driver, vehicle, driver_seat))
			continue;
		board_plan.vehicle = vehicle;
		board_plan.driver = driver;
		board_plan.attacker_or_flipper = attacker;
		board_next(PLAN_SEATS);
		break;
	}
	board_turn++;
}

static void board_waits_for_driver(const byte *object, unsigned int since)
{
	if (board_rider(board_plan.vehicle, board_seat_of(object, true)) == board_plan.driver)
	{
		board_counts.seated++;
		board_next(PLAN_DRIVES);
	}
	else if (since > BOARD_ASKS + BOARD_DRIVER_GRACE_MS)
	{
		printf("%sthe vehicle %lx: player %ld did not get to drive it\n", who, (unsigned long)board_number(object), board_plan.driver);
		board_next(PLAN_RESTS);
	}
}

static void board_sends_who_boards(const byte *object)
{
	if (!board_puts_attacker())
	{
		board_next(PLAN_RESTS);
		return;
	}
	board_counts.tries++;
	board_counts.moving.tries += board_plan.speed > BOARD_MOVING_SPEED;
	board_limit = seat_definition(object, board_seat_of(object, false))->maximum_relative_speed;
	board_plan.seat = NONE;
	board_plan.too_fast = false;
	board_next(PLAN_BOARDS);
}

/* Record the boarding seat and, for a moving vehicle, its speed when the attacker got on. */
static void board_got_on(long seat)
{
	real speed = board_speed(board_plan.vehicle);
	board_plan.seat = seat;
	board_counts.boarded++;
	if (board_plan.speed <= BOARD_MOVING_SPEED)
		return;
	auto &moving = board_counts.moving;
	moving.slowest = moving.boarded && moving.slowest < speed ? moving.slowest : speed;
	moving.fastest = moving.fastest > speed ? moving.fastest : speed;
	moving.boarded++;
}

/* Wait for the driver to leave and the attacker to take the wheel or jump off, as the seat requires. */
static void board_waits_for_boarding(const byte *object, unsigned int since)
{
	long attacker = board_plan.attacker_or_flipper, parent = NONE;
	long unit = player_unit(attacker, &parent), driver_seat = board_seat_of(object, true);
	long sits = unit != NONE && parent == board_plan.vehicle ? board_seat_under(unit) : NONE;
	board_plan.too_fast = board_plan.too_fast || (board_plan.seat == NONE && board_speed(board_plan.vehicle) > board_limit);
	if (sits != NONE && sits != driver_seat && board_plan.seat == NONE)
		board_got_on(sits);
	bool takes = board_plan.seat != NONE && (seat_definition(object, board_plan.seat)->flag_bits >> _seat_take_target_bit & 1);
	bool out = board_rider(board_plan.vehicle, driver_seat) != board_plan.driver;
	if (board_plan.seat != NONE && out && (takes ? sits == driver_seat : sits == NONE))
	{
		const s_network_session_player *players = (const s_network_session_player *)voice_get_players();
		long host_member = voice_get_host_member();
		(takes ? board_counts.taken : board_counts.thrown)++;
		if (players[attacker].member_index == host_member)
			board_counts.boarding.by_host++;
		else if (players[board_plan.driver].member_index == host_member)
			board_counts.boarding.against_host++;
		else
			board_counts.boarding.between_clients++;
		board_next(PLAN_RESTS);
		board_plan.rest += takes ? BOARD_LEAVES : 0;
	}
	else if (since > BOARD_WAITS)
	{
		printf("%sthe vehicle %lx, at a speed of %.1f (its seat takes %.1f): player %ld %s\n", who, (unsigned long)board_number(object),
			board_plan.speed, board_limit, attacker,
			board_plan.seat != NONE ? "got on, and it did not end as the seat has it" : board_plan.too_fast ? "did not get on, it went too fast" : "did not get on");
		if (board_plan.seat == NONE && board_plan.too_fast)
		{
			board_counts.tries--;
			board_counts.moving.tries--;
			board_counts.moving.too_fast++;
		}
		board_next(PLAN_RESTS);
	}
}

/* Advance the host's trial, abandoning it if the vehicle has disappeared. */
static void board_host_frame(void)
{
	unsigned int since = port_link_test_milliseconds() - board_plan.since;
	const byte *object = board_plan.step == PLAN_RESTS ? NULL : object_data(board_plan.vehicle);
	if (board_plan.step != PLAN_RESTS && !object)
	{
		board_next(PLAN_RESTS);
		return;
	}
	switch (board_plan.step)
	{
	case PLAN_RESTS:
		if (since < board_plan.rest)
			break;
		if (board_roofs_only || board_rounds % BOARD_ROOF_INTERVAL == BOARD_ROOF_INTERVAL - 1)
			board_lays_one();
		else
			board_seats_a_driver();
		break;
	case PLAN_SEATS:
		board_waits_for_driver(object, since);
		break;
	case PLAN_DRIVES:
		if (since >= BOARD_DRIVES)
			board_sends_who_boards(object);
		break;
	case PLAN_BOARDS:
		board_waits_for_boarding(object, since);
		break;
	case PLAN_FALLS:
		if (since >= BOARD_ROOF)
			board_sends_flipper();
		break;
	case PLAN_FLIPS:
		board_waits_for_flip(object, since);
		break;
	}
}

/* Record a change of seat or vehicle orientation at this frame's shared time. */
static void record_ride(long key, long value)
{
	board_notes[board_note_count].clock = board_seen_until;
	board_notes[board_note_count].key = key;
	board_notes[board_note_count].value = value;
	board_note_count++;
}

/* every copy: who sits where, and which vehicles lie on their roofs */
static void board_frame(void)
{
	if (!board_asked && !drive_asked)
		return;
	if (leads() && board_asked)
		board_host_frame();
	board_seen_until = port_link_test_shared_milliseconds();
	for (long i = 0; i < PLAYERS; i++)
	{
		long parent = NONE, unit = player_unit(i, &parent), value = NONE;
		byte *vehicle = unit != NONE && parent != NONE ? object_data(parent) : NULL;
		if (vehicle)
			value = (board_number(vehicle) & 0xffff) * BOARD_SEAT_STRIDE + board_seat_under(unit);
		if ((board_known && board_was[i] == value) || board_note_count >= BOARD_NOTES)
			continue;
		board_was[i] = value;
		record_ride(i, value);
	}
	long vehicles[MAXIMUM_VEHICLES], count = find_vehicles(vehicles);
	for (long k = 0; k < count; k++)
	{
		const byte *object = object_data(vehicles[k]);
		long shared = board_number(object), slot = shared & (BOARD_SHARED - 1);
		real up = ((const s_unit_record *)object)->up.k;
		/* between the two it is on its way, or leans on something: one that
		   hangs at the very line would be over it on one copy and under it on
		   another */
		signed char lies = up < -0.3f ? BOARD_ON_ROOF : up > 0.8f ? BOARD_ON_WHEELS : board_roof[slot];
		if (shared == NONE || !lies || lies == board_roof[slot] || board_note_count >= BOARD_NOTES)
			continue;
		board_roof[slot] = lies;
		record_ride(BOARD_VEHICLE + slot, lies == BOARD_ON_ROOF);
	}
	board_known = true;
}

static void board_ends(const char *directory)
{
	if (!board_asked && !drive_asked)
		return;
	static char text[(BOARD_NOTES + 1) * BOARD_BYTES_PER_LINE];
	int at = 0;
	for (long i = 0; i < board_note_count; i++)
		at += sprintf(text + at, "%u 0 %ld %ld\n", board_notes[i].clock, board_notes[i].key, board_notes[i].value);
	at += sprintf(text + at, "%u 0 -1 0\n", board_seen_until);
	char file[1024];
	path(file, directory, house_file("rides"));
	check(board_note_count < BOARD_NOTES && port_link_test_write(file, text, at) == 0, "and who sat where is written");
	if (leads() && board_asked)
	{
		const auto &counts = board_counts;
		const auto &boarding = counts.boarding;
		const auto &moving = counts.moving;
		const auto &roofs = counts.roofs;
		printf("%svehicles: a player drove %ld times; another went for it %ld times, got on %ld times, then drove it itself %ld times and threw the driver out "
			"and jumped off %ld times: %ld by the host's player, %ld to it, %ld between clients\n", who,
			counts.seated, counts.tries, counts.boarded, counts.taken, counts.thrown, boarding.by_host, boarding.against_host, boarding.between_clients);
		check(board_roofs_only || (counts.boarded > 0 && counts.boarded * 3 >= counts.tries * 2),
			"a player gets at one who drives a vehicle, two times of three at least");
		check(counts.taken + counts.thrown >= counts.boarded - 1, "and each time it ends as the seat has it, but for one at the very end");
		printf("%svehicles that drove on: %ld tries, %ld got on, at a speed of %.1f to %.1f (the seat takes %.1f), and it went too fast %ld times; laid on their roofs: %ld, turned over %ld times, %ld by "
			"the host's player, %ld by a client's, and %ld fell back at the first try\n", who, moving.tries, moving.boarded,
			moving.slowest, moving.fastest, board_limit, moving.too_fast,
			roofs.placed, roofs.flipped, roofs.by_host, roofs.by_client, roofs.fell_back);
		check(roofs.flipped > 0 && roofs.flipped * 3 >= roofs.placed * 2, "a player turns a vehicle over, two times of three at least");
	}
	/* The count includes offers seen while X was up. */
	printf("%sthe game offered this copy's players %ld times to turn a vehicle over\n", who, board_flip_offers);
	board_note_count = 0;
	memset(&board_counts, 0, sizeof(board_counts));
	memset(board_roof, 0, sizeof(board_roof));
	board_flip_offers = 0;
	memset(&board_plan, 0, sizeof(board_plan));
	board_known = false;
}

#endif
