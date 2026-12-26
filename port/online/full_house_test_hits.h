/* port: what the distance between the copies does to a fight, in the full
   house. full_house_test.cpp and full_house_plans_test.cpp include this file.

   A client's shot goes to the host as an event or by the trigger in its
   controls, and the host decides the damage (simulation_event_send_weapon_fire 0xa7d50,
   simulation_event_send_damage_aftermath 0xa80f0). So a hit counts once the
   shot is there, and who fired sees the shield fall once the host's word is
   back.

   With PORT_TEST_HITS 1 players of different machines meet in twos, again and
   again, up to four pairs at a time: the host writes the plan into a file
   that every copy reads (hits_plan_file), then puts one beside the other. The first
   aims at the other, where its own copy draws it, and from the plan's time on
   attacks for HITS_FIRE or until the other is dead there. The other
   faces it and stands still or runs from side to side; nobody aims ahead
   of a runner. Everybody else only runs about.
   Each copy writes down (DIR/NAME-hits, a line for each meeting) when
   it saw the first shot, the first loss of shield or body, and the death, by
   the clock that all copies share, how many rounds went and how many times the
   other was hurt, how far apart the two were as it began, with a clear line or
   not, and whether its own player aimed with the mouse and through a scope. A
   copy that only looks on has to show the rounds too.

   PORT_TEST_WAY (PORT_TEST_WAY2 for the second game, ...) says with what: 0
   the weapon the kind of game gives, 3 to 18 the one that number of the
   variant's setting for the first weapon gives (multiplayer_weapon_from_setting
   0x19eda0), and the numbers from HITS_BLOW on what hits_manner says of each.
   For a blow or a sword the first walks up to the other. An attack that uses no
   rounds counts from the press of its button.

   Four ways aim a little beside the other. Two are with the battle rifle, from the
   hip and through its scope: the game's help with the aim bends the shots of a
   gamepad's player so that they hit. Whoever aims with the mouse
   (full_house_test_mouse.h) has no such help and has to miss, but for a round now
   and then by the rifle's own spread. Needles and a charged bolt fly after their
   target, so everybody's have to hit. In these ways one pair meets at a time, for a
   shot that misses flies on. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_HITS_H
#define PORT_ONLINE_FULL_HOUSE_TEST_HITS_H

bool weapon_has_ammunition(long weapon_index);
short player_control_requested_magnification_index(long user_index);	/* the zoom level a local player asked for; NONE: none */

enum
{
	HITS_STOP = 800,	/* who is fired at stands still for so long before the other is put there, */
	HITS_AIM = 3000,	/* and the first shot is due so long after the plan, to give the moved player time to turn */
	HITS_FIRE = 2500,
	HITS_AFTER = 1500,	/* and so long after it the copies still look */
	HITS_REST = 1000,
	HITS_SIDE = 1100,	/* a runner turns back after so long */
	HITS_PAIRS = 4,		/* at a time */
	HITS_MEETINGS = 400,
	HITS_BLOW = 100,	/* the ways that are not a weapon's number */
	HITS_GRENADE = 101,
	HITS_BESIDE = 102,
	HITS_SCOPE = 103,
	HITS_NEEDLES = 104,
	HITS_CHARGED = 105,
	HITS_RIFLE = 3,		/* the weapons they are fought with, by the setting's numbers, */
	HITS_PLASMA_PISTOL = 6,
	HITS_NEEDLER = 12,
	HITS_SWORD = 17,	/* and the weapon that has nothing that fires */
	HITS_ZOOM = 1500	/* so long before the first shot who fires looks for its scope */
};
static const real HITS_ASIDE = 0.3f;	/* so far from the middle of the other a player aims: past its body, well within what the help reaches */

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
	s_hits_pair plan;
	unsigned int shot, hurt, dead;	/* the shared clock when this copy saw each first, or 0 */
	real apart;			/* the two when the first shot was due, and whether nothing was between them */
	bool sees;
	long rounds;
	long hurts;
	real shield, body;		/* the last look at the victim */
	long victim_unit;
	int pressing;			/* a blow or the like: since when this copy's player presses, after the plan's time, */
	bool pressed;			/* and whether it does now */
	long weapon;			/* the shooter's at the last look, and its barrels' counts of their shots then */
	byte counts[2];
	bool by_mouse;			/* the shooter is this copy's and aims with the mouse, */
	bool by_scope;			/* and looked through the scope as it fired */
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

/* whether a shot from one player's eyes to where it would aim at another gets
   there: no wall, glass or crate is between them */
static bool hits_reaches(long shooter, const real *at, long victim, const real *there)
{
	point3f eyes;
	vector3f along;
	s_ray_hit what;
	eyes.x = at[0];
	eyes.y = at[1];
	eyes.z = at[2] + 0.62f;
	along.i = there[0] - eyes.x;
	along.j = there[1] - eyes.y;
	along.k = there[2] + FIRE_AIM - eyes.z;
	return !collision_ray(SHOT_RAY, &eyes, &along, player_unit(shooter, NULL), NONE, NULL, &what) || what.object_index == player_unit(victim, NULL);
}

/* the weapon a player holds, or NONE */
static long hits_weapon(long player)
{
	byte *object = object_data(player_unit(player, NULL));
	long slot = object ? *(char *)(object + 0x212) : NONE;
	return slot >= 0 && slot < 4 ? ((long *)(object + 0x218))[slot] : NONE;
}

/* the rounds in it (weapons.cpp's s_weapon: its first magazine at 0x224, the
   loaded rounds 8 into it), or NONE */
static long hits_loaded(long player)
{
	byte *weapon = object_data(hits_weapon(player));
	return weapon ? *(short *)(weapon + 0x22c) : NONE;
}

/* the shots of the shooter's weapon since the last look. Its two barrels, 0x34
   bytes each from 0x1a4, count them (weapons.cpp's s_weapon_barrel,
   marker_counter): on the copy whose player shoots, and on one that is told of
   the shot and fires it again (c_weapon_fire_event, 0xa2ba0) */
static long hits_shots(s_hits_seen *seen)
{
	long index = hits_weapon(seen->plan.shooter), shots = 0;
	const byte *weapon = object_data(index);
	for (int i = 0; weapon && i < 2; i++)
	{
		byte count = weapon[0x1a4 + i * 0x34 + 0x2e];
		if (index == seen->weapon)
			shots += (byte)(count - seen->counts[i]);
		seen->counts[i] = count;
	}
	seen->weapon = index;
	return shots;
}

static long hits_way;		/* the meetings' way of this game */

/* how a way is fought */
struct s_hits_manner
{
	long way;
	long weapon;		/* by the setting's number; 0: what the kind of game gives */
	int button;
	int every, pressed;	/* the button is pressed so often, for so long; every 0: held */
	real reach;		/* from how near */
	bool is_a_press;	/* the press itself is the attack, and not the rounds that go */
	real apart;		/* the two are put so far apart; 0: beside each other */
	real aside;		/* and the shooter aims so far beside */
};

static s_hits_manner hits_manner(void)
{
	enum {BLOW = 1, GRENADE = 6, TRIGGER = 7};
	static const real ANY = 1000.0f;
	static const s_hits_manner manners[] =
	{
		{0, 0, TRIGGER, 0, 0, ANY, false, 0.0f, 0.0f},
		{HITS_SWORD, HITS_SWORD, TRIGGER, 1200, 250, 2.4f, true, 0.0f, 0.0f},	/* it lunges */
		{HITS_BLOW, 0, BLOW, 1200, 250, 0.9f, true, 0.0f, 0.0f},
		{HITS_GRENADE, 0, GRENADE, 1200, 250, ANY, true, 0.0f, 0.0f},
		{HITS_BESIDE, HITS_RIFLE, TRIGGER, 400, 250, ANY, false, 8.0f, HITS_ASIDE},
		{HITS_SCOPE, HITS_RIFLE, TRIGGER, 400, 250, ANY, false, 16.0f, HITS_ASIDE},
		{HITS_NEEDLES, HITS_NEEDLER, TRIGGER, 0, 0, ANY, false, 8.0f, HITS_ASIDE},
		{HITS_CHARGED, HITS_PLASMA_PISTOL, TRIGGER, 2400, 1200, ANY, false, 8.0f, HITS_ASIDE}
	};
	for (unsigned i = 0; i < sizeof(manners) / sizeof(manners[0]); i++)
		if (manners[i].way == hits_way)
			return manners[i];
	/* any other weapon may want its trigger pulled anew for each shot */
	s_hits_manner fires = {hits_way, hits_way, TRIGGER, 400, 250, ANY, false, 0.0f, 0.0f};
	return fires;
}

/* the next meeting under way after one (NULL: the first), or NULL */
static s_hits_seen *hits_now(s_hits_seen *after = NULL)
{
	s_hits_seen *seen = after ? after + 1 : hits_seen + (hits_count > HITS_PAIRS ? hits_count - HITS_PAIRS : 0);
	while (seen < hits_seen + hits_count && (int)(port_link_test_shared_milliseconds() - (seen->from + HITS_FIRE + HITS_AFTER)) >= 0)
		seen++;
	return seen < hits_seen + hits_count ? seen : NULL;
}

/* where each looks from its own eyes: at the other's chest unless the attack calls for another aim */
static vector3f hits_direction(const real *at, const real *there, bool attacks)
{
	vector3f along = {there[0] - at[0], there[1] - at[1], there[2] + FIRE_AIM - at[2] - 0.62f};
	if (attacks && hits_way == HITS_GRENADE)
		along.k = 2.0f * (there[2] - at[2] - 0.62f);	/* a grenade flies on and rolls: at the ground half way */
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

/* who attacks presses its button, near enough for that */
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
	if (manner.is_a_press && down && !seen->pressed)
	{
		seen->rounds++;
		if (!seen->shot)
			seen->shot = port_link_test_shared_milliseconds();
	}
	seen->pressed = down;
}

/* the gamepad of the two who meet; everybody else only runs */
static void hits_pad(long local, s_pad_state *pad)
{
	if (!hits_asked)
		return;
	memset(pad->analog, 0, sizeof(pad->analog));
	long player = g_local_player_assignments ? g_local_player_assignments->entries[local] : NONE, unit;
	if (player == NONE)
		return;
	player &= 15;
	s_hits_seen *seen = hits_now();
	while (seen && player != seen->plan.shooter && player != seen->plan.victim)
		seen = hits_now(seen);
	if (!seen)
		return;
	bool attacks = player == seen->plan.shooter;
	pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
	real at[3], there[3];
	if (!drawn_place(attacks ? seen->plan.victim : seen->plan.shooter, &unit, there) || !player_unit_position(player, at))
		return;
	vector3f along = hits_direction(at, there, attacks);
	real away = sqrtf(along.i * along.i + along.j * along.j + along.k * along.k);
	if (away < 0.05f)
		return;
	along.i /= away;
	along.j /= away;
	along.k /= away;
	look_along(local, &along);
	seen->by_mouse = attacks && port_window_mouse_aims((int)local);
	int since = (int)(port_link_test_shared_milliseconds() - seen->from);
	bool zoomed = player_control_requested_magnification_index(local) != NONE;
	if (attacks && hits_way == HITS_SCOPE && !zoomed && since > -HITS_ZOOM && (since + HITS_ZOOM) % 500 < 100)
		pad->buttons |= 0x80;		/* the right stick pressed */
	if (attacks && since >= 0 && !seen->rounds)
		seen->by_scope = zoomed;
	if (attacks && since >= 0 && since < HITS_FIRE && !seen->dead)
		hits_attack(seen, since, away, pad);
	if (!attacks && seen->plan.runs && since > -HITS_SIDE / 2 && since < HITS_FIRE)
		pad->left_x = (since + HITS_SIDE / 2) / HITS_SIDE % 2 ? -32767 : 32767;
}

/* ammunition for the meeting, or grenades (a unit's two counts are at
   0x23e); a blow needs neither */
static bool hits_is_armed(long player)
{
	const byte *unit = object_data(player_unit(player, NULL));
	if (hits_way == HITS_GRENADE)
		return unit && (unit[0x23e] || unit[0x23f]);
	return hits_way == HITS_BLOW || (hits_way ? hits_weapon(player) != NONE && weapon_has_ammunition(hits_weapon(player)) : hits_loaded(player) > 15);
}

/* where the shooter of a meeting is put */
static bool hits_place(const real *victim, long turn, real *place)
{
	real apart = hits_manner().apart;
	return apart ? objective_in_sight(victim, turn, apart, 2.0f, place) : objective_beside(victim, turn, place);
}

/* the host: who meets next; and once who is fired at has stopped, the other
   is put beside it */
static void hits_host_frame(void)
{
	static long turn;
	static unsigned int last;
	static bool put = true;
	unsigned int now = port_link_test_shared_milliseconds();
	long players = session()->player_count;
	real middle[3], place[3];
	if (!put && now - last >= HITS_STOP)
	{
		put = true;
		for (long k = 0; k < hits_plan.count; k++)
			if (player_unit_position(hits_plan.pairs[k].victim, middle) && hits_place(middle, hits_plan.number + k, place))
				objective_put(hits_plan.pairs[k].shooter, place);
	}
	if (now - last < HITS_AIM + HITS_FIRE + HITS_AFTER + HITS_REST || players < 2 || !g_game_time_globals || g_game_time_globals->game_time < 150)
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
		plan.pairs[plan.count++].runs = !hits_manner().aside && (hits_plan.number + plan.count) % 2;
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
		put = false;
	}
}

/* every copy: what became of a meeting under way */
static void hits_look(s_hits_seen *seen, unsigned int now)
{
	bool begun = (int)(now - seen->from) >= 0;
	long loaded = hits_loaded(seen->plan.shooter), unit = player_unit(seen->plan.victim, NULL), shots = hits_shots(seen);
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
		if (player_unit_position(seen->plan.shooter, at) && player_unit_position(seen->plan.victim, there))
		{
			seen->apart = separation(at, there);
			seen->sees = hits_reaches(seen->plan.shooter, at, seen->plan.victim, there);
		}
	}
	else if (seen->victim_unit != NONE && !seen->dead)
	{
		bool gone = !has_unit || unit != seen->victim_unit || !voice_player_is_alive(seen->plan.victim);
		if (gone || shield < seen->shield - 0.005f || body < seen->body - 0.005f)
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

/* every copy looks for a new plan every tenth of a second and watches the meetings each frame */
static void hits_frame(void)
{
	if (!hits_asked)
		return;
	if (leads())
		hits_host_frame();
	static unsigned int read_at;
	unsigned int now = port_link_test_shared_milliseconds();
	if (now - read_at >= 100)
	{
		read_at = now;
		s_hits_plan plan;
		char file[1024];
		hits_plan_file(file);
		/* told by its time: the numbers begin anew when somebody left or came
		   back, and the file still holds the last plan from before */
		if (port_link_test_read(file, &plan, sizeof(plan)) == sizeof(plan) && plan.from != hits_plan.from)
		{
			hits_plan = plan;
			/* one that this copy hears of too late is not looked at */
			for (long k = 0; (int)(plan.from - now) > 200 && k < plan.count && k < HITS_PAIRS && hits_count < HITS_MEETINGS; k++)
			{
				memset(&hits_seen[hits_count], 0, sizeof(hits_seen[0]));
				hits_seen[hits_count].number = plan.number * 10 + k;
				hits_seen[hits_count].from = plan.from;
				hits_seen[hits_count].plan = plan.pairs[k];
				hits_seen[hits_count].weapon = NONE;
				hits_seen[hits_count++].victim_unit = NONE;
			}
		}
	}
	for (s_hits_seen *seen = hits_now(); seen; seen = hits_now(seen))
		hits_look(seen, now);
}

static void hits_anew(void)
{
	hits_count = 0;
	memset(&hits_plan, 0, sizeof(hits_plan));
}

static void hits_ends(const char *directory)
{
	static char text[HITS_MEETINGS * 160];
	char file[1024];
	int at = 0;
	if (!hits_asked)
		return;
	printf("%sthe meetings: way %ld, a magazine of %ld\n", who, hits_way, hits_full);
	hits_full = 0;
	for (long i = 0; i < hits_count; i++)
	{
		const s_hits_seen *seen = &hits_seen[i];
		at += sprintf(text + at, "%ld %ld %ld %ld %u %u %u %u %ld %ld %.2f %d %d %d\n", seen->number, seen->plan.shooter, seen->plan.victim, seen->plan.runs, seen->from,
			seen->shot, seen->hurt, seen->dead, seen->rounds, seen->hurts, seen->apart, seen->sees, seen->by_mouse, seen->by_scope);
	}
	path(file, directory, house_file("hits"));
	check(hits_count > 0 && port_link_test_write(file, text, at) == 0, "and what it saw of the meetings");
}

#endif
