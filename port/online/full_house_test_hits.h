/* port: this test measures how the delay between copies affects a fight
   in the full house. full_house_test.cpp and full_house_plans_test.cpp
   include this file.

   Start at hits_frame. It reads the plan and watches each fight on every
   copy. On the host it also calls hits_host_frame to choose the pairs and
   move the shooters. hits_pad controls the local players.

   A client's shot goes to the host as an event or by the trigger in its
   controls, and the host decides the damage (simulation_event_send_weapon_fire 0xa7d50,
   simulation_event_send_damage_aftermath 0xa80f0). A hit counts at the first
   sign of damage the host records. A projectile can take time to reach its
   target. Who fired sees the shield fall once the host's word is back.

   With PORT_TEST_HITS 1 players of different machines meet in twos, again and
   again, up to four pairs at a time: the host writes the plan into a file
   that every copy reads (hits_plan_file), then puts one beside the other. The first
   aims at the other, where its own copy draws it, and from the plan's time on
   attacks for HITS_FIRE or until the other is dead there. The other
   faces it and stands still or runs from side to side; nobody aims ahead
   of a runner. Everybody else runs about and, when needed, picks up a
   second weapon or switches to sticking grenades.
   Each copy writes down (DIR/NAME-hits, a line for each meeting) when
   it saw the first shot, the first sign of damage and the death, by
   the clock that all copies share, how many rounds went and how many times the
   other was hurt, how far apart the two were as it began, with a clear line or
   not, and whether its own player aimed with the mouse and requested zoom.
   The comparison requires the copies that watch to show at least 75 percent
   of the expected rounds between them. It excludes blows, grenade throws
   and sword attacks, which only the attacker's copy counts by button presses.

   PORT_TEST_WAY (PORT_TEST_WAY2 for the second game, ...) chooses the attack. 0
   leaves the weapon that the kind of game gives. 3 to 20 choose the first weapon
   by its number in the variant's setting (multiplayer_weapon_from_setting
   0x19eda0). A ready-made preset replaces that choice. The numbers from
   HITS_BLOW on are listed in the enum below, and
   hits_manner has the details of each.
   For a blow or a sword the first walks up to the other. An attack that uses no
   rounds counts from the press of its button. With HITS_BOTH_HANDS the first holds a
   weapon in each hand and fires both. With HITS_SECOND it fires only that in its
   second hand, so that every hit is that weapon's. With HITS_STICK it throws
   grenades that stick to who is hit. The host lets everybody find such a weapon or
   grenade between the meetings (full_house_test_looks.h).

   Four ways aim a little beside the other. Two are with the battle rifle, from the
   hip (HITS_BESIDE) and through its scope (HITS_SCOPE). The game's help with the
   aim bends the shots of a gamepad's player so that they hit. Whoever aims with the mouse
   (full_house_test_mouse.h) has no such help and has to miss, but for a round now
   and then by the rifle's own spread. Needles and a charged bolt fly after their
   target. For these two attacks, at least 75 percent of the meetings that count
   must have a hit. In these ways one pair meets at a time, for a
   shot that misses flies on. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_HITS_H
#define PORT_ONLINE_FULL_HOUSE_TEST_HITS_H

#include "full_house_test_pad.h"

bool weapon_has_ammunition(long weapon_index);
short player_control_requested_magnification_index(long user_index);	/* the zoom level a local player asked for; NONE: none */

enum
{
	HITS_START_TICKS = 5 * TICKS_A_SECOND,	/* wait five seconds of game time before pairing players */
	/* HITS_STOP through HITS_SIDE are in milliseconds. */
	HITS_STOP = 800,	/* the host tries to place the shooter this long after the plan's timestamp, */
	HITS_AIM = 3000,	/* and the first shot is due so long after the plan, to give the moved player time to turn */
	HITS_FIRE = 2500,
	HITS_AFTER = 1500,	/* and so long after it the copies still look */
	HITS_REST = 1000,
	HITS_SIDE = 1100,	/* a runner turns back after so long */
	HITS_PLAN_POLL_MS = 100,
	HITS_GRENADE_CYCLE_MS = 1000,
	HITS_GRENADE_PRESS_MS = 200,
	HITS_ZOOM_CYCLE_MS = 500,
	HITS_ZOOM_PRESS_MS = 100,
	HITS_NOTICE_MS = 200,	/* the plan must arrive more than this long before the first shot */
	HITS_DEFAULT_MIN_ROUNDS = 16,
	HITS_PLAN_STRIDE = 10,	/* the last decimal digit identifies the pair within a plan */
	HITS_PAIRS = 4,		/* at a time */
	HITS_MEETINGS = 400,
	HITS_BYTES_PER_LINE = 160,
	HITS_BLOW = 100,	/* the ways that are not a weapon's number: a blow, */
	HITS_GRENADE = 101,	/* a thrown grenade, */
	HITS_BESIDE = 102,	/* the rifle from the hip, aimed a little beside the other, */
	HITS_SCOPE = 103,	/* the same through its scope, */
	HITS_NEEDLES = 104,	/* the needler, aimed beside: its needles fly after the target, */
	HITS_CHARGED = 105,	/* the plasma pistol's charged bolt, aimed beside: it does too, */
	HITS_BOTH_HANDS = 106,	/* a weapon in each hand, and both fire, */
	HITS_SECOND = 107,	/* a weapon in each hand, and only the second fires, */
	HITS_STICK = 108,	/* a grenade that sticks to who is hit */
	HITS_RIFLE = 3,		/* the weapons they are fought with, by the setting's numbers, */
	HITS_PLASMA_PISTOL = 6,
	HITS_NEEDLER = 12,
	HITS_SWORD = 17,	/* and the weapon that has nothing that fires */
	HITS_ZOOM = 1500	/* milliseconds before the first shot when the shooter starts trying to zoom */
};
static const real HITS_MAX_HEIGHT_DIFFERENCE = 2.0f;	/* between shooter and victim */
static const real HITS_ASIDE = 0.3f;	/* so far from the middle of the other a player aims: past its body, well within what the help reaches */

/* a shield that falls by more than this in a frame was hit. An overshield runs out
   by itself, and a client is told so in steps of 0.012 */
static const real HITS_HURT = 0.015f;

struct s_hits_pair
{
	long shooter;
	long victim;
	long runs;
};

struct s_hits_plan
{
	long number;		/* from 1 */
	unsigned int from;	/* the shared clock when the first shot is due */
	long count;
	s_hits_pair pairs[HITS_PAIRS];
};

struct s_hits_seen
{
	long number;			/* the plan's, and its pair's */
	unsigned int from;
	s_hits_pair pair;
	unsigned int shot, hurt, dead;	/* the shared clock when this copy saw each first, or 0 */
	real apart;			/* distance at the last look before firing, or -1 if unavailable */
	bool sees;			/* whether the line of fire was clear when measured */
	long rounds;
	long hurts;
	real shield, body;		/* the last look at the victim */
	long victim_unit;
	int pressing;			/* a blow or the like: since when this copy's player presses, after the plan's time, */
	bool pressed;			/* and whether it does now */
	long weapons[k_unit_hand_count];	/* the shooter's at the last look, and their barrels' counts of their shots then */
	byte counts[k_unit_hand_count][k_weapon_barrel_slots];
	bool by_mouse;			/* the shooter is this copy's and aims with the mouse, */
	bool by_scope;			/* and requests zoom at the last check before the first recorded attack */
};

static bool hits_asked;			/* PORT_TEST_HITS */
static long hits_full;			/* the most rounds seen in the magazine of who meets somebody */
static s_hits_seen hits_seen[HITS_MEETINGS];
static long hits_count;
static s_hits_plan hits_plan;		/* the last one this copy read */
static const char *hits_directory;

/* the plans' file of this game: one name, whichever copy leads and writes it */
static void hits_plan_file(char *file)
{
	char name[40];
	sprintf(name, house_game > 1 ? "host-hits-plan-%ld" : "host-hits-plan", house_game);
	path(file, hits_directory, name);
}

/* Returns true if the line from the shooter's eyes to the victim's chest
   is clear of walls, glass, crates and other obstacles. This check uses
   the chest even when the shooter aims elsewhere. The collision ray needs
   the full displacement from the eye position, before normalization. */
static bool hits_reaches(long shooter, const real *at, long victim, const real *there)
{
	point3f eyes;
	vector3f along;
	s_ray_hit what;
	eyes.x = at[0];
	eyes.y = at[1];
	eyes.z = at[2] + EYES;
	along.i = there[0] - eyes.x;
	along.j = there[1] - eyes.y;
	along.k = there[2] + FIRE_AIM - eyes.z;
	return !collision_ray(SHOT_RAY, &eyes, &along, player_unit(shooter, NULL), NONE, NULL, &what) || what.object_index == player_unit(victim, NULL);
}

/* the weapon in a player's first or second hand, or NONE */
static long hits_weapon(long player, long hand = _unit_hand_primary)
{
	return held_weapon(unit_data(player_unit(player, NULL)), hand);
}

/* the rounds in the magazine of its first weapon, or NONE */
static long hits_loaded(long player)
{
	const s_weapon_firing_view *weapon = (const s_weapon_firing_view *)object_data(hits_weapon(player));
	return weapon ? weapon->magazines[0].rounds_loaded : NONE;
}

/* Count accepted firing attempts since the last look. Each barrel advances
   marker_counter in weapons.cpp's s_weapon_barrel once per attempt, even on
   battery failure or when the attempt includes extra shots. This happens on
   the copy whose player shoots and on one that receives the shot and fires
   it again (c_weapon_fire_event, 0xa2ba0). */
static long hits_shots(s_hits_seen *seen)
{
	enum {MARKER_COUNTER = 0x2e};
	long shots = 0;
	for (long hand = 0; hand < k_unit_hand_count; hand++)
	{
		long index = hits_weapon(seen->pair.shooter, hand);
		const s_weapon_firing_view *weapon = (const s_weapon_firing_view *)object_data(index);
		for (long i = 0; weapon && i < k_weapon_barrel_slots; i++)
		{
			byte count = ((const byte *)&weapon->barrels[i])[MARKER_COUNTER];
			if (index == seen->weapons[hand])
				shots += (byte)(count - seen->counts[hand][i]);
			seen->counts[hand][i] = count;
		}
		seen->weapons[hand] = index;
	}
	return shots;
}

static long hits_way;		/* the meetings' way of this game */

/* how a way is fought */
struct s_hits_manner
{
	long way;
	long weapon;		/* by the setting's number; 0: what the kind of game gives */
	int button;
	int second_button;	/* pressed with it, or 0: with a weapon in each hand the left trigger fires the second */
	int every, pressed;	/* milliseconds between presses and milliseconds held down. Zero for every means hold continuously. */
	real reach;		/* from how near */
	bool is_a_press;	/* the press itself is the attack, and not the rounds that go */
	real apart;		/* the two are put so far apart; 0: beside each other */
	real aside;		/* and the shooter aims so far beside */
};

/* Return how this game's way (hits_way) is fought. A way without a row in the
   table is a weapon's number: that weapon, with its trigger pulled anew for each
   shot. */
static s_hits_manner hits_manner(void)
{
	static const real ANY = 1000.0f;
	/* the columns: way, weapon, button, second button, milliseconds between presses,
	   milliseconds held down, reach, whether the press is the attack, how far apart
	   the two are put, how far beside the shooter aims */
	static const s_hits_manner manners[] =
	{
		{0, 0, PAD_FIRE, 0, 0, 0, ANY, false, 0.0f, 0.0f},
		{HITS_SWORD, HITS_SWORD, PAD_FIRE, 0, 1200, 250, 2.4f, true, 0.0f, 0.0f},	/* it lunges */
		{HITS_BLOW, 0, PAD_BLOW, 0, 1200, 250, 0.9f, true, 0.0f, 0.0f},
		{HITS_GRENADE, 0, PAD_GRENADE, 0, 1200, 250, ANY, true, 0.0f, 0.0f},
		{HITS_BESIDE, HITS_RIFLE, PAD_FIRE, 0, 400, 250, ANY, false, 8.0f, HITS_ASIDE},
		{HITS_SCOPE, HITS_RIFLE, PAD_FIRE, 0, 400, 250, ANY, false, 16.0f, HITS_ASIDE},
		{HITS_NEEDLES, HITS_NEEDLER, PAD_FIRE, 0, 0, 0, ANY, false, 8.0f, HITS_ASIDE},
		{HITS_CHARGED, HITS_PLASMA_PISTOL, PAD_FIRE, 0, 2400, 1200, ANY, false, 8.0f, HITS_ASIDE},
		{HITS_BOTH_HANDS, 0, PAD_FIRE, PAD_GRENADE, 400, 250, ANY, false, 0.0f, 0.0f},
		{HITS_SECOND, 0, PAD_GRENADE, 0, 400, 250, ANY, false, 0.0f, 0.0f},
		{HITS_STICK, 0, PAD_GRENADE, 0, 1200, 250, ANY, true, 0.0f, 0.0f}
	};
	for (unsigned i = 0; i < sizeof(manners) / sizeof(manners[0]); i++)
		if (manners[i].way == hits_way)
			return manners[i];
	/* any other weapon may want its trigger pulled anew for each shot */
	s_hits_manner fires = {hits_way, hits_way, PAD_FIRE, 0, 400, 250, ANY, false, 0.0f, 0.0f};
	return fires;
}

/* True when the last observation period has ended, even if the shared clock wrapped. */
static bool meeting_is_over(unsigned int from)
{
	return (int)(port_link_test_shared_milliseconds() - (from + HITS_FIRE + HITS_AFTER)) >= 0;
}

/* Return the next meeting this copy still watches, or NULL if none remains.
   Pass NULL to start with the first. A meeting starts when this copy accepts
   the plan, before the first shot is due. It ends HITS_AFTER milliseconds
   after the firing period ends. */
static s_hits_seen *next_watched_meeting(s_hits_seen *after = NULL)
{
	s_hits_seen *seen = after ? after + 1 : hits_seen + (hits_count > HITS_PAIRS ? hits_count - HITS_PAIRS : 0);
	while (seen < hits_seen + hits_count && meeting_is_over(seen->from))
		seen++;
	return seen < hits_seen + hits_count ? seen : NULL;
}

/* where each looks from its own eyes: at the other's chest unless the attack calls for another aim */
static vector3f hits_direction(const real *at, const real *there, bool attacks)
{
	vector3f along = aim_at_chest(at, there, EYES);
	if (attacks && hits_way == HITS_GRENADE)
		along.k = 2.0f * (there[2] - at[2] - EYES);	/* a grenade flies on and rolls: at the ground half way */
	real aside = attacks ? hits_manner().aside : 0.0f;
	if (aside)
	{
		real across = sqrtf(along.i * along.i + along.j * along.j);
		vector3f straight = along;
		along.i -= straight.j / across * aside;
		along.j += straight.i / across * aside;
	}
	return along;
}

/* Moves the attacker within reach and presses the attack buttons on schedule.
   For attacks that use no rounds, each new press counts as one attack.
   The first such press also sets the time of the first attack. */
static void hits_attack(s_hits_seen *seen, int since, real away, s_pad_state *pad)
{
	s_hits_manner manner = hits_manner();
	if (away > manner.reach)
	{
		pad->left_y = 32767;
		seen->pressed = false;
		return;
	}
	if (manner.is_a_press && !seen->pressing)
		seen->pressing = since;
	bool down = !manner.every || (since - seen->pressing) % manner.every < manner.pressed;
	if (down)
		pad->analog[manner.button] = 255;
	if (down && manner.second_button)
		pad->analog[manner.second_button] = 255;
	if (manner.is_a_press && down && !seen->pressed)
	{
		seen->rounds++;
		if (!seen->shot)
			seen->shot = port_link_test_shared_milliseconds();
	}
	seen->pressed = down;
}

/* whether this way of the meetings needs a weapon in each hand */
static bool hits_with_two(void)
{
	return hits_way == HITS_BOTH_HANDS || hits_way == HITS_SECOND;
}

/* what the players of this way have to find first */
static dword hits_wanted(void)
{
	return hits_with_two() ? FIND_WEAPON : hits_way == HITS_STICK ? FIND_STICKING_GRENADE : FIND_NOTHING;
}

/* the gamepad of the two who meet; everybody else only runs, picks up a second
   weapon where one is needed, and takes the grenades that stick in the hand */
static void hits_pad(long local, s_pad_state *pad)
{
	if (!hits_asked)
		return;
	memset(pad->analog, 0, sizeof(pad->analog));
	long player = house_local_player(local), unit;
	if (player == NONE)
		return;
	s_hits_seen *seen = next_watched_meeting();
	while (seen && player != seen->pair.shooter && player != seen->pair.victim)
		seen = next_watched_meeting(seen);
	if (!seen)
	{
		const s_unit_record *body = unit_data(player_unit(player, NULL));
		if (hits_with_two())
			finds_pad(local, pad);
		else if (hits_way == HITS_STICK && has_sticking_grenades(player) && body->current_grenade_index != STICKING_GRENADE &&
			port_link_test_milliseconds() % HITS_GRENADE_CYCLE_MS < HITS_GRENADE_PRESS_MS)
			pad->analog[PAD_SWITCH_GRENADE] = 255;
		return;
	}
	bool attacks = player == seen->pair.shooter;
	pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
	real at[3], there[3];
	if (!drawn_place(attacks ? seen->pair.victim : seen->pair.shooter, &unit, there) || !player_unit_position(player, at))
		return;
	vector3f along = hits_direction(at, there, attacks);
	real away;
	if (!normalize_aim(along, &away))
		return;
	look_along(local, &along);
	seen->by_mouse = attacks && port_window_mouse_aims((int)local);
	int since = (int)(port_link_test_shared_milliseconds() - seen->from);
	bool zoomed = player_control_requested_magnification_index(local) != NONE;
	if (attacks && hits_way == HITS_SCOPE && !zoomed && since > -HITS_ZOOM &&
		(since + HITS_ZOOM) % HITS_ZOOM_CYCLE_MS < HITS_ZOOM_PRESS_MS)
		pad->buttons |= RIGHT_STICK_IN;		/* the right stick pressed */
	if (attacks && since >= 0 && !seen->rounds)
		seen->by_scope = zoomed;
	if (attacks && since >= 0 && since < HITS_FIRE && !seen->dead)
		hits_attack(seen, since, away, pad);
	if (!attacks && seen->pair.runs && since > -HITS_SIDE / 2 && since < HITS_FIRE)
		pad->left_x = (since + HITS_SIDE / 2) / HITS_SIDE % 2 ? -32767 : 32767;
}

/* ammunition for the meeting, in both hands where the second one fires, or
   grenades of the kind it is fought with; a blow needs neither */
static bool hits_is_armed(long player)
{
	const s_unit_record *unit = unit_data(player_unit(player, NULL));
	if (hits_way == HITS_GRENADE)
		return unit && unit->both_grenade_counts != 0;
	if (hits_way == HITS_STICK)
		return has_sticking_grenades(player);	/* which kind a client's player has in its hand the host learns with the throw */
	if (hits_with_two())
		return holds_two_weapons(player) && weapon_has_ammunition(hits_weapon(player)) && weapon_has_ammunition(hits_weapon(player, _unit_hand_offhand));
	if (!hits_way)
		return hits_loaded(player) >= HITS_DEFAULT_MIN_ROUNDS;
	return hits_way == HITS_BLOW || (hits_weapon(player) != NONE && weapon_has_ammunition(hits_weapon(player)));
}

/* Searches for a place to put the shooter near the victim or at the
   distance the attack requires. Returns true if it finds one and writes it to
   place. */
static bool hits_place(const real *victim, long turn, real *place)
{
	real apart = hits_manner().apart;
	return apart ? objective_in_sight(victim, turn, apart, HITS_MAX_HEIGHT_DIFFERENCE, place) : objective_beside(victim, turn, place);
}

/* a bit for each player of a meeting that was planned and is not over */
static dword hits_busy(void)
{
	dword busy = 0;
	if (!meeting_is_over(hits_plan.from))
		for (long k = 0; k < hits_plan.count; k++)
			busy |= 1 << hits_plan.pairs[k].shooter | 1 << hits_plan.pairs[k].victim;
	return busy;
}

/* Plan the next pairs. HITS_STOP milliseconds after each plan, time enough for the targets to stand still, try once to
   move its shooters to their places. */
static void hits_host_frame(void)
{
	static long turn;
	static unsigned int last;
	static bool placement_attempted = true;
	unsigned int now = port_link_test_shared_milliseconds();
	long players = session()->player_count;
	real middle[3], place[3];
	if (!placement_attempted && now - last >= HITS_STOP)
	{
		placement_attempted = true;
		for (long k = 0; k < hits_plan.count; k++)
			if (player_unit_position(hits_plan.pairs[k].victim, middle) && hits_place(middle, hits_plan.number + k, place))
				objective_put(hits_plan.pairs[k].shooter, place);
	}
	if (hits_wanted())
		finds_host_frame(hits_wanted(), hits_busy());
	if (now - last < HITS_AIM + HITS_FIRE + HITS_AFTER + HITS_REST || players < 2 ||
		!g_game_time_globals || g_game_time_globals->game_time < HITS_START_TICKS)
		return;
	const s_network_session_player *who_plays = (const s_network_session_player *)voice_get_players();
	s_hits_plan plan;
	memset(&plan, 0, sizeof(plan));
	dword busy = 0;
	/* pairs in turn, alternating standing and running within a plan unless aiming beside */
	for (long k = 0; k < players * (players - 1) && plan.count < (hits_manner().aside ? 1 : HITS_PAIRS); k++)
	{
		long number = turn + k, shooter = number % players, victim = (shooter + 1 + number / players % (players - 1)) % players;
		if ((busy >> shooter | busy >> victim) & 1 || who_plays[shooter].member_index == who_plays[victim].member_index ||
			!voice_player_is_alive(shooter) || !voice_player_is_alive(victim) || !hits_is_armed(shooter) ||
			!player_unit_position(victim, middle) || !hits_place(middle, number, place))
			continue;
		busy |= 1 << shooter | 1 << victim;
		plan.pairs[plan.count].shooter = shooter;
		plan.pairs[plan.count].victim = victim;
		plan.pairs[plan.count].runs = !hits_manner().aside && (hits_plan.number + plan.count) % 2;
		plan.count++;
	}
	turn += plan.count + 1;
	if (!plan.count)
		return;
	plan.number = hits_plan.number + 1;
	plan.from = now + HITS_AIM;
	char file[1024];
	hits_plan_file(file);
	if (port_link_test_write(file, &plan, sizeof(plan)) == 0)
	{
		last = now;
		placement_attempted = false;
	}
}

/* Records what this copy sees of one meeting each frame. Before firing
   is due, it measures the distance and checks the line of fire. From
   then on it counts shots and signs of damage and records when it first
   sees a shot, damage or death. hits_attack counts attacks that use
   button presses instead of rounds. */
static void hits_look(s_hits_seen *seen, unsigned int now)
{
	bool begun = (int)(now - seen->from) >= 0;
	long loaded = hits_loaded(seen->pair.shooter), unit = player_unit(seen->pair.victim, NULL), shots = hits_shots(seen);
	if (begun && shots && !hits_manner().is_a_press)
	{
		seen->rounds += shots;
		if (!seen->shot)
			seen->shot = now;
	}
	if (loaded > hits_full)
		hits_full = loaded;
	real shield = 0.0f, body = 0.0f;
	bool has_unit = unit_vitality(unit, &shield, &body);
	if (!begun)
	{
		real at[3], there[3];
		seen->victim_unit = unit;
		seen->apart = -1.0f;
		if (player_unit_position(seen->pair.shooter, at) && player_unit_position(seen->pair.victim, there))
		{
			seen->apart = separation(at, there);
			seen->sees = hits_reaches(seen->pair.shooter, at, seen->pair.victim, there);
		}
	}
	else if (seen->victim_unit != NONE && !seen->dead)
	{
		bool gone = !has_unit || unit != seen->victim_unit || !voice_player_is_alive(seen->pair.victim);
		if (gone || shield < seen->shield - HITS_HURT || body < seen->body - HITS_HURT)
		{
			seen->hurts++;
			if (!seen->hurt)
				seen->hurt = now;
		}
		if (gone)
			seen->dead = now;
	}
	seen->shield = shield;
	seen->body = body;
}

/* Remember even a late plan so the next poll skips it. Watch only pairs announced in time. */
static void watch_new_meetings(const s_hits_plan &plan, unsigned int now)
{
	hits_plan = plan;
	if ((int)(plan.from - now) <= HITS_NOTICE_MS)
		return;
	for (long k = 0; k < plan.count && k < HITS_PAIRS && hits_count < HITS_MEETINGS; k++)
	{
		s_hits_seen &seen = hits_seen[hits_count];
		memset(&seen, 0, sizeof(seen));
		seen.number = plan.number * HITS_PLAN_STRIDE + k;
		seen.from = plan.from;
		seen.pair = plan.pairs[k];
		seen.weapons[_unit_hand_primary] = seen.weapons[_unit_hand_offhand] = NONE;
		seen.victim_unit = NONE;
		hits_count++;
	}
}

/* every copy looks for a new plan every tenth of a second and watches the meetings each frame */
static void hits_frame(void)
{
	if (!hits_asked)
		return;
	if (leads())
		hits_host_frame();
	static unsigned int read_at;
	unsigned int now = port_link_test_shared_milliseconds();
	if (now - read_at >= HITS_PLAN_POLL_MS)
	{
		read_at = now;
		s_hits_plan plan;
		char file[1024];
		hits_plan_file(file);
		/* Identify a new plan by the time its first shot is due. When a player
		   leaves or returns, plan numbers can repeat and the file can still
		   hold the last plan from before. */
		if (port_link_test_read(file, &plan, sizeof(plan)) == sizeof(plan) && plan.from != hits_plan.from)
			watch_new_meetings(plan, now);
	}
	for (s_hits_seen *seen = next_watched_meeting(); seen; seen = next_watched_meeting(seen))
		hits_look(seen, now);
}

static void hits_anew(void)
{
	hits_count = 0;
	memset(&hits_plan, 0, sizeof(hits_plan));
}

static void hits_ends(const char *directory)
{
	static char text[HITS_MEETINGS * HITS_BYTES_PER_LINE];
	char file[1024];
	int at = 0;
	if (!hits_asked)
		return;
	printf("%sthe meetings: way %ld, a magazine of %ld\n", who, hits_way, hits_full);
	hits_full = 0;
	for (long i = 0; i < hits_count; i++)
	{
		const s_hits_seen *seen = &hits_seen[i];
		at += sprintf(text + at, "%ld %ld %ld %ld %u %u %u %u %ld %ld %.2f %d %d %d\n", seen->number, seen->pair.shooter, seen->pair.victim, seen->pair.runs, seen->from,
			seen->shot, seen->hurt, seen->dead, seen->rounds, seen->hurts, seen->apart, seen->sees, seen->by_mouse, seen->by_scope);
	}
	path(file, directory, house_file("hits"));
	check(hits_count > 0 && port_link_test_write(file, text, at) == 0, "and what it saw of the meetings");
}

#endif
