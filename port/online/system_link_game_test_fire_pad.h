/* The system link game test drives a shooter in a vehicle and records
   the shots and damage each copy sees. Start at pad_fire for one frame.
   system_link_game_test_fire.h has the plan of a cycle.
   Part of system_link_game_test.cpp. */
#ifndef PORT_ONLINE_SYSTEM_LINK_GAME_TEST_FIRE_PAD_H
#define PORT_ONLINE_SYSTEM_LINK_GAME_TEST_FIRE_PAD_H

/* Returns true and updates best and forward if the aim point is more
   than 0.01 away and closer than the previous best. A negative best
   means there is no previous aim point. On false both outputs stay put. */
static bool nearer_aim(const real *from, const real *to, real &best, vector3f &forward)
{
	real dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] + FIRE_AIM - from[2];
	real distance = (real)sqrt((double)(dx * dx + dy * dy + dz * dz));
	if (!(distance > 0.01f && (best < 0.0f || distance < best)))
		return false;
	best = distance;
	forward.i = dx / distance;
	forward.j = dy / distance;
	forward.k = dz / distance;
	return true;
}

/* Turns the shooter's player to its target, FIRE_AIM above that unit's origin.
   Only the shooter's own copy calls it. A target stays the target while that
   player has a unit. Without one, the nearest other player becomes the target.
   The others stand at about the same distance, so an aim at the nearest of each
   frame would swing between them, and a turret's gun, which turns only so far a
   tick, would hit neither */
static void aim_at_target(long own, long local_index, long *target)
{
	real from[3], to[3], best = -1.0f;
	vector3f forward;
	if (!player_unit_position(own, from))
		return;
	if (*target != NONE && player_unit_position(*target, to))
	{
		if (nearer_aim(from, to, best, forward))
			player_control_point_view(local_index, &forward);
		return;
	}
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
		if (i != own && player_unit_position(i, to) && nearer_aim(from, to, best, forward))
			*target = i;
	if (best > 0.0f)
		player_control_point_view(local_index, &forward);
}

/* Lists the vehicles found on this copy and marks the ones the shooter
   can choose from at the start of the first cycle. */
static void list_the_vehicles(void)
{
	long all[MAXIMUM_VEHICLES], armed[MAXIMUM_VEHICLES];
	long count = find_vehicles(all), armed_count = find_vehicles(armed, true);
	for (long v = 0; v < count; v++)
	{
		byte *object = object_data(all[v]);
		bool chosen = false;
		long gunner_seats = 0;
		long seats = object ? vehicle_seats(object, &gunner_seats) : 0;
		for (long a = 0; a < armed_count; a++)
			chosen = chosen || armed[a] == all[v];
		printf("%svehicle 0x%lx: %ld seats, %ld of them a gunner's, weapon 0x%lx%s\n", who, (unsigned long)all[v],
			seats, gunner_seats, object ? (unsigned long)vehicle_weapon(object) : 0xffffffffUL,
			chosen ? " (one the shooters take a seat in)" : "");
	}
}

/* Clears this copy's record of cycle k and enters its shooter. The vehicle, the
   target and the units are NONE until the fire begins, and objects_start is -1. */
static void fire_cycle_begins(long k, long shooter)
{
	s_fire_cycle *cycle = &own_fire.cycles[k];
	memset(cycle, 0, sizeof(*cycle));
	cycle->shooter = shooter;
	cycle->vehicle = NONE;
	cycle->target = NONE;
	cycle->objects_start = -1;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
		cycle->units[i] = NONE;
	if (k + 1 > own_fire.count)
		own_fire.count = k + 1;
}

/* Turns a shooter on foot toward the nearest eligible armed vehicle
   more than 0.01 and less than SEAT_NEAR away horizontally. Returns true
   when the shooter should press X to enter, or to leave a seat without
   the controls_weapon flag if another try remains. t counts milliseconds into this try. */
static bool shooter_tries_for_seat(long own, long local_index, bool seated, unsigned int t, bool another_try)
{
	bool pressed = seat_try_presses_x(t);
	if (!seated)
	{
		long vehicles[MAXIMUM_VEHICLES];
		long count = armed_vehicles_for_fire(vehicles);
		face_nearest_vehicle(own, local_index, vehicles, count);
		return pressed;
	}
	return pressed && another_try && !in_gunner_seat(player_unit(own, NULL));
}

/* the fire's start: the shooter's seat, and what the others have to lose */
static void note_the_start(s_fire_cycle *cycle, long shooter, long shooter_unit, long shooter_parent)
{
	cycle->vehicle = shooter_unit != NONE ? shooter_parent : NONE;
	cycle->gunner_flags = cycle->vehicle == NONE ? 0 :
		(in_gunner_seat(shooter_unit) ? GUNNER_SEAT : 0) | (gunner_seat_occupant(cycle->vehicle) == shooter_unit ? GUNNER_OF_VEHICLE : 0);
	cycle->objects_start = g_object_headers ? g_object_headers->actual_count : 0;
	cycle->objects_most = cycle->objects_start;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		long unit_index = i == shooter ? NONE : player_unit(i, NULL);
		real shield = 0.0f, body = 0.0f;
		if (unit_index == NONE || !unit_vitality(unit_index, &shield, &body))
			continue;
		cycle->units[i] = unit_index;
		cycle->shield_start[i] = cycle->shield_least[i] = shield;
		cycle->body_start[i] = cycle->body_least[i] = body;
	}
}

/* Returns true if another player's shield or body drops by more than
   0.01 from its starting value or the test marks the unit as killed. */
static bool fire_hurt_anybody(const s_fire_cycle *cycle)
{
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
		if (fire_hurt(cycle, i))
			return true;
	return false;
}

/* Records one frame of the firing period or the second that follows.
   During firing it counts frames in a seat and frames with a barrel
   firing. It records when this copy first sees a barrel in the firing
   state. It keeps tracking the
   object count, damage to other players and the time of the first
   injury for another second because shots may still be on their way. */
static void note_the_fire(s_fire_cycle *cycle, bool firing, bool sits)
{
	if (firing)
	{
		cycle->fire_frames++;
		if (sits)
			cycle->sat_frames++;
		if (cycle->vehicle != NONE && vehicle_barrel_firing(cycle->vehicle))
		{
			cycle->shot_frames++;
			if (!cycle->shot)
				cycle->shot = port_link_test_shared_milliseconds();
		}
	}
	if (g_object_headers && g_object_headers->actual_count > cycle->objects_most)
		cycle->objects_most = g_object_headers->actual_count;
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		if (cycle->units[i] == NONE)
			continue;
		real shield = 0.0f, body = 0.0f;
		if (cycle->killed[i] || player_unit(i, NULL) != cycle->units[i] || !unit_vitality(cycle->units[i], &shield, &body))
			cycle->killed[i] = 1;
		else
		{
			if (shield < cycle->shield_least[i])
				cycle->shield_least[i] = shield;
			if (body < cycle->body_least[i])
				cycle->body_least[i] = body;
		}
	}
	if (!cycle->hurt && fire_hurt_anybody(cycle))
		cycle->hurt = port_link_test_shared_milliseconds();
}

/* Decides whether to leave a vehicle out of later cycles. Each copy uses
   its own record half a second after firing ends. The shooter must be the
   vehicle's gunner at the start and occupy a seat in every firing frame.
   If nobody takes damage, the copy leaves the vehicle out provided the
   shooters have another choice and the exclusion list has room. */
static void judge_the_fire(s_fire_cycle *cycle)
{
	cycle->judged = 1;
	long armed[MAXIMUM_VEHICLES];
	if (cycle->vehicle != NONE && (cycle->gunner_flags & GUNNER_OF_VEHICLE) && cycle->sat_frames == cycle->fire_frames &&
		!fire_hurt_anybody(cycle) && find_vehicles(armed, true) > 1 && harmless_count < MAXIMUM_VEHICLES)
	{
		harmless_vehicles[harmless_count++] = cycle->vehicle;
		printf("%svehicle 0x%lx: its gunner held the trigger through the fire (a barrel firing in %ld of %ld frames) "
			"and hurt nobody: left out of the later cycles\n", who, (unsigned long)cycle->vehicle,
			cycle->shot_frames, cycle->fire_frames);
	}
}

enum
{
	FIRE_LIST_WINDOW_MS = 100,  /* list the vehicles only at the start of the first seat try */
	FIRE_JUDGE_DELAY_MS = 500   /* allow shots to arrive after the trigger goes up */
};

/* Sets the gamepad for this frame of the fire cycle, and keeps this copy's record
   of the cycle. The host also surveys the places and puts the players in theirs.
   With PORT_TEST_KILL_EDGE it first tries to move a vehicle, once a game
   (kill_edge_move) */
static void pad_fire(bool hosting, s_pad_state *pad)
{
	/* where the run is: the cycle k, c milliseconds into it, and its shooter */
	long ticks = game_ticks();
	long players = port_link_test_setting_number("PORT_TEST_MEMBERS", 2);
	if (hosting && !kill_edge_done && ticks >= KILL_EDGE_TICKS && port_link_test_setting_number("PORT_TEST_KILL_EDGE", 0) != 0)
		kill_edge_move();
	if (ticks < FIRST_CYCLE_TICK || players < 2 || players > SAMPLED_PLAYERS)
		return;
	long cycle_ticks = FIRE_CYCLE * TICKS_A_SECOND / 1000;
	long k = (ticks - FIRST_CYCLE_TICK) / cycle_ticks;
	unsigned int c = (unsigned int)((ticks - FIRST_CYCLE_TICK) % cycle_ticks) * 1000 / TICKS_A_SECOND;
	long shooter = k % players;
	long local_index = NONE, parent = NONE;
	long own = own_player(&local_index);
	bool seated = own != NONE && player_unit(own, &parent) != NONE && parent != NONE;
	s_fire_cycle *cycle = k < FIRE_CYCLES ? &own_fire.cycles[k] : NULL;
	if (cycle && cycle->shooter == NONE)
		fire_cycle_begins(k, shooter);

	/* the shooter gets its seat */
	long shooter_parent = NONE;
	long shooter_unit = player_unit(shooter, &shooter_parent);
	bool shooter_sits = shooter_unit != NONE && shooter_parent != NONE;
	if (c < FIRE_SEAT_TO)
	{
		if (k == 0 && c < FIRE_LIST_WINDOW_MS && !fire_listed)
		{
			fire_listed = true;
			list_the_vehicles();
		}
		if (hosting && !places_surveyed)
			survey_places(true, players - 1);
		if (hosting)
			place_by_vehicles(FIRST_FIRE_TRY + k * TRY_NUMBERS_PER_WINDOW + (long)(c / VARIED_TRY), shooter);
		if (own == shooter &&
			shooter_tries_for_seat(own, local_index, seated, c % VARIED_TRY, c + VARIED_TRY < FIRE_SEAT_TO))
			pad->analog[_gamepad_button_x] = 255;
		return;
	}
	if (!cycle || c >= FIRE_LEAVE_TO)
		return;

	/* the others are put before its vehicle */
	if (c < FIRE_FROM)
	{
		if (hosting && !cycle->placed && shooter_sits)
			cycle->placed = place_before_vehicle(shooter, shooter_parent);
		return;
	}

	/* it fires, and then leaves the seat */
	bool firing = c < FIRE_TO;
	if (cycle->objects_start < 0)
		note_the_start(cycle, shooter, shooter_unit, shooter_parent);
	note_the_fire(cycle, firing, shooter_sits);
	if (own == shooter && seated)
	{
		if (firing)
		{
			aim_at_target(own, local_index, &cycle->target);
			pad->analog[_gamepad_button_right_trigger] = 255;
		}
		else if (c < FIRE_TO + LEAVE_SEAT_PRESS_MS)
			pad->analog[_gamepad_button_x] = 255;
	}
	if (c >= FIRE_TO + FIRE_JUDGE_DELAY_MS && !cycle->judged)
		judge_the_fire(cycle);
}

/* a cycle as this copy saw it, one line */
static void fire_report(long k, const s_fire_cycle *cycle)
{
	printf("%svehicle fire, cycle %ld: shooter %ld ", who, k, cycle->shooter);
	if (cycle->vehicle == NONE)
		printf("had no seat when the fire began");
	else
		printf("sat in vehicle 0x%lx (%s gunner's seat, %s the vehicle's gunner) for %ld of %ld frames of the fire",
			(unsigned long)cycle->vehicle, (cycle->gunner_flags & GUNNER_SEAT) ? "a" : "not a",
			(cycle->gunner_flags & GUNNER_OF_VEHICLE) ? "and" : "not",
			cycle->sat_frames, cycle->fire_frames);
	printf("; objects %ld, at most %ld; a barrel firing in %ld frames", cycle->objects_start, cycle->objects_most,
		cycle->shot_frames);
	if (cycle->target != NONE)
		printf(" (this copy's shooter aimed at player %ld)", cycle->target);
	for (long i = 0; i < SAMPLED_PLAYERS; i++)
	{
		if (cycle->units[i] == NONE)
			continue;
		printf("; player %ld shield %.2f to %.2f, body %.2f to %.2f%s", i, cycle->shield_start[i],
			cycle->shield_least[i], cycle->body_start[i], cycle->body_least[i], cycle->killed[i] ? ", killed" : "");
	}
	printf("\n");
}

#endif
