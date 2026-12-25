/* port: what the distance between the copies does to a fight, in the full
   house. full_house_test.cpp includes this file and nothing else does.

   A client's shot goes to the host as an event, and the host alone finds
   what it hit (simulation_event_send_weapon_fire 0xa7d50,
   simulation_event_send_damage_aftermath 0xa80f0). So a hit counts once the
   shot is there, and who fired sees the shield fall once the host's word is
   back.

   With PORT_TEST_HITS 1 players of different machines meet in twos, again and
   again, up to four pairs at a time: the host puts one beside the other and
   writes the plan into DIR/host-hits-plan, which every copy reads. The first aims at the other, where
   its own copy draws it, and from the plan's time on holds the trigger, for
   HITS_FIRE or until the other is dead there. The other faces it and stands
   still, or in every second meeting runs from side to side; nobody aims ahead
   of a runner. Everybody else runs about and fires at nothing. Each copy
   writes down (DIR/NAME-hits, a line for each meeting) when it saw the first
   shot, the first loss of shield or body, and the death, by the clock that
   all copies share, how many rounds went and how many times the other was
   hurt, and how far apart the two were as it began, with a clear line or not.

   In every game each copy also looks for players who jump on its screen
   (DIR/NAME-jumps): at each tick, how far the place where it draws a player
   on foot is from the one before, on the ground. A run is 0.08 a tick at the
   most. A client puts another's player right at once when it is more than
   0.2 off (0.8 in the air), and draws the way there smoothly when that is
   not more than 1 (simulation_object_choose_correction 0xa9f70,
   simulation_object_move_at_once 0xaab40). The last line has the ticks
   it looked at a player of another machine, and at its own. */

bool simulation_object_get_smoothed_position(long index, vector3f *position);

enum
{
	HITS_STOP = 800,	/* who is fired at stands still for so long before the other is put there, */
	HITS_AIM = 3000,	/* and the first shot is so long after the plan: the moved player is there on every copy, and has turned */
	HITS_FIRE = 2500,
	HITS_AFTER = 1500,	/* and so long after it the copies still look */
	HITS_REST = 1000,
	HITS_SIDE = 1100,	/* a runner turns back after so long */
	HITS_PAIRS = 4,		/* at a time */
	HITS_MEETINGS = 400,
	JUMP_NOTES = 20000
};
static const real JUMP_STEP = 0.25f;	/* in one tick, on the ground: three times a run */

struct s_hits_pair
{
	long shooter;
	long victim;
	long runs;
};

struct s_hits_plan
{
	long number;		/* from 1 */
	unsigned int from;	/* the shared clock at the first shot */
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
	long loaded;			/* and at the shooter's weapon */
	long victim_unit;
};

static bool hits_asked;			/* PORT_TEST_HITS */
static s_hits_seen hits_seen[HITS_MEETINGS];
static long hits_count;
static s_hits_plan hits_plan;
static const char *hits_directory;

static struct { unsigned int clock; long player; long own; real step; real from[3]; real to[3]; } jump_notes[JUMP_NOTES];	/* own 2: the test moved it */
static long jump_count;
static long jump_ticks[2];		/* looked at: another's player, an own one */
static real jump_last[PLAYERS][3];
static long jump_unit[PLAYERS];
static long jump_game_time;

/* where this copy draws a player on foot */
static bool drawn_place(long player, long *unit, real *place)
{
	long parent = NONE;
	*unit = player_unit(player, &parent);
	if (*unit == NONE || parent != NONE || !player_unit_position(player, place))
		return false;
	vector3f shown;
	if (simulation_object_get_smoothed_position(*unit, &shown))
	{
		place[0] = shown.i;
		place[1] = shown.j;
		place[2] = shown.k;
	}
	return true;
}

static void jumps_frame(void)
{
	long now = g_game_time_globals ? g_game_time_globals->game_time : 0, passed = now - jump_game_time;
	if (!passed)
		return;
	jump_game_time = now;
	for (long i = 0; i < PLAYERS; i++)
	{
		long unit;
		real place[3];
		static unsigned int put_at[PLAYERS];
		if (objective_put_at[i] != put_at[i] && jump_count < JUMP_NOTES && player_unit_position(i, place))
		{
			put_at[i] = objective_put_at[i];
			jump_notes[jump_count].clock = port_link_test_shared_milliseconds();
			jump_notes[jump_count].player = i;
			jump_notes[jump_count].own = 2;
			jump_notes[jump_count].step = 0.0f;
			memcpy(jump_notes[jump_count].from, place, sizeof(place));
			memcpy(jump_notes[jump_count++].to, place, sizeof(place));
		}
		if (!drawn_place(i, &unit, place))
		{
			jump_unit[i] = NONE;
			continue;
		}
		bool own = (house.own_mask >> i & 1) != 0;
		/* a copy that did several ticks at once drew only the last */
		if (jump_unit[i] == unit && passed > 0 && passed <= 4)
		{
			real x = place[0] - jump_last[i][0], y = place[1] - jump_last[i][1], step = sqrtf(x * x + y * y);
			jump_ticks[own]++;
			if (step > JUMP_STEP * (real)passed && jump_count < JUMP_NOTES)
			{
				jump_notes[jump_count].clock = port_link_test_shared_milliseconds();
				jump_notes[jump_count].player = i;
				jump_notes[jump_count].own = own;
				jump_notes[jump_count].step = step;
				memcpy(jump_notes[jump_count].from, jump_last[i], sizeof(place));
				memcpy(jump_notes[jump_count++].to, place, sizeof(place));
			}
		}
		jump_unit[i] = unit;
		memcpy(jump_last[i], place, sizeof(place));
	}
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

/* the rounds in the weapon a player holds (weapons.cpp's s_weapon: its first
   magazine at 0x224, the loaded rounds 8 into it), or NONE */
static long hits_loaded(long player)
{
	long unit = player_unit(player, NULL);
	byte *object = object_data(unit);
	long slot = object ? *(char *)(object + 0x212) : NONE;
	byte *weapon = slot >= 0 && slot < 4 ? object_data(((long *)(object + 0x218))[slot]) : NULL;
	return weapon ? *(short *)(weapon + 0x22c) : NONE;
}

/* the next meeting under way after one (NULL: the first), or NULL */
static s_hits_seen *hits_now(s_hits_seen *after = NULL)
{
	s_hits_seen *seen = after ? after + 1 : hits_seen + (hits_count > HITS_PAIRS ? hits_count - HITS_PAIRS : 0);
	while (seen < hits_seen + hits_count && (int)(port_link_test_shared_milliseconds() - (seen->from + HITS_FIRE + HITS_AFTER)) >= 0)
		seen++;
	return seen < hits_seen + hits_count ? seen : NULL;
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
	bool fires = player == seen->plan.shooter;
	pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
	real at[3], there[3];
	vector3f along;
	if (!drawn_place(fires ? seen->plan.victim : seen->plan.shooter, &unit, there) || !player_unit_position(player, at))
		return;
	along.i = there[0] - at[0];
	along.j = there[1] - at[1];
	along.k = there[2] + FIRE_AIM - at[2] - 0.62f;
	real length = sqrtf(along.i * along.i + along.j * along.j + along.k * along.k);
	if (length < 0.05f)
		return;
	along.i /= length;
	along.j /= length;
	along.k /= length;
	player_control_point_view(local, &along);
	int since = (int)(port_link_test_shared_milliseconds() - seen->from);
	if (fires && since >= 0 && since < HITS_FIRE && !seen->dead)
		pad->analog[7] = 255;
	if (!fires && seen->plan.runs && since > -HITS_SIDE / 2 && since < HITS_FIRE)
		pad->left_x = (since + HITS_SIDE / 2) / HITS_SIDE % 2 ? -32767 : 32767;
}

/* a loaded weapon in the player's hand, which fires while the trigger is held */
static bool hits_is_armed(long player)
{
	return hits_loaded(player) > 15;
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
			if (player_unit_position(hits_plan.pairs[k].victim, middle) && objective_beside(middle, hits_plan.number + k, place))
				objective_put(hits_plan.pairs[k].shooter, place);
	}
	if (now - last < HITS_AIM + HITS_FIRE + HITS_AFTER + HITS_REST || players < 2 || !g_game_time_globals || g_game_time_globals->game_time < 150)
		return;
	const s_network_session_player *who_plays = (const s_network_session_player *)voice_get_players();
	s_hits_plan plan;
	memset(&plan, 0, sizeof(plan));
	dword busy = 0;
	/* every pair in turn, one time standing and the next running */
	for (long k = 0; k < players * (players - 1) && plan.count < HITS_PAIRS; k++)
	{
		long number = turn + k, shooter = number % players, victim = (shooter + 1 + number / players % (players - 1)) % players;
		if ((busy >> shooter | busy >> victim) & 1 || who_plays[shooter].member_index == who_plays[victim].member_index ||
			!voice_player_is_alive(shooter) || !voice_player_is_alive(victim) || !hits_is_armed(shooter) ||
			!player_unit_position(victim, middle) || !objective_beside(middle, number, place))
			continue;
		busy |= 1 << shooter | 1 << victim;
		plan.pairs[plan.count].shooter = shooter;
		plan.pairs[plan.count].victim = victim;
		plan.pairs[plan.count++].runs = (hits_plan.number + plan.count) % 2;
	}
	turn += plan.count + 1;
	if (!plan.count)
		return;
	plan.number = hits_plan.number + 1;
	plan.from = now + HITS_AIM;
	char file[1024];
	path(file, hits_directory, house_file("hits-plan"));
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
	long loaded = hits_loaded(seen->plan.shooter), unit = player_unit(seen->plan.victim, NULL);
	if (begun && loaded != NONE && seen->loaded != NONE && loaded < seen->loaded)
	{
		seen->rounds += seen->loaded - loaded;
		if (!seen->shot)
			seen->shot = now;
	}
	seen->loaded = loaded;
	real shield = 0.0f, body = 0.0f;
	bool there = unit_vitality(unit, &shield, &body);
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
		bool gone = !there || unit != seen->victim_unit || !voice_player_is_alive(seen->plan.victim);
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

static void hits_frame(void)
{
	jumps_frame();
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
		char file[1024], name[40];
		sprintf(name, house_game > 1 ? "host-hits-plan-%ld" : "host-hits-plan", house_game);
		path(file, hits_directory, name);
		if (port_link_test_read(file, &plan, sizeof(plan)) == sizeof(plan) && plan.number > hits_plan.number)
		{
			hits_plan = plan;
			/* one that this copy hears of too late is not looked at */
			for (long k = 0; (int)(plan.from - now) > 200 && k < plan.count && k < HITS_PAIRS && hits_count < HITS_MEETINGS; k++)
			{
				memset(&hits_seen[hits_count], 0, sizeof(hits_seen[0]));
				hits_seen[hits_count].number = plan.number * 10 + k;
				hits_seen[hits_count].from = plan.from;
				hits_seen[hits_count].plan = plan.pairs[k];
				hits_seen[hits_count].loaded = NONE;
				hits_seen[hits_count++].victim_unit = NONE;
			}
		}
	}
	for (s_hits_seen *seen = hits_now(); seen; seen = hits_now(seen))
		hits_look(seen, now);
}

static void hits_anew(void)
{
	hits_count = jump_count = 0;
	jump_ticks[0] = jump_ticks[1] = 0;
	memset(&hits_plan, 0, sizeof(hits_plan));
	for (long i = 0; i < PLAYERS; i++)
		jump_unit[i] = NONE;
}

static void hits_ends(const char *directory)
{
	static char text[(JUMP_NOTES + 1) * 100];
	char file[1024];
	int at = 0;
	for (long i = 0; i < jump_count; i++)
		at += sprintf(text + at, "%u %ld %ld %.3f %.2f %.2f %.2f %.2f %.2f %.2f\n", jump_notes[i].clock, jump_notes[i].player, jump_notes[i].own,
			jump_notes[i].step, jump_notes[i].from[0], jump_notes[i].from[1], jump_notes[i].from[2], jump_notes[i].to[0], jump_notes[i].to[1],
			jump_notes[i].to[2]);
	at += sprintf(text + at, "0 -1 %ld %ld 0 0 0 0 0 0\n", jump_ticks[0], jump_ticks[1]);
	path(file, directory, house_file("jumps"));
	check(jump_count < JUMP_NOTES && port_link_test_write(file, text, at) == 0, "and who jumped on its screen");
	if (!hits_asked)
		return;
	at = 0;
	for (long i = 0; i < hits_count; i++)
	{
		const s_hits_seen *seen = &hits_seen[i];
		at += sprintf(text + at, "%ld %ld %ld %ld %u %u %u %u %ld %ld %.2f %d\n", seen->number, seen->plan.shooter, seen->plan.victim, seen->plan.runs, seen->from,
			seen->shot, seen->hurt, seen->dead, seen->rounds, seen->hurts, seen->apart, seen->sees);
	}
	path(file, directory, house_file("hits"));
	check(hits_count > 0 && port_link_test_write(file, text, at) == 0, "and what it saw of the meetings");
}
