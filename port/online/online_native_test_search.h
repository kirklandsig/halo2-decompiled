/* Included by connection_test.cpp. The list of games, then the observer's probes.
   The search leaves out forged answers because on a home network we
   rely on the random lookup number and the session's key identifier.

   On a working network a listed game with room in the list appears within
   five seconds. After two seconds of silence it goes. Two games with the
   same name keep their own descriptions and choosing either reaches that
   host. An old answer cannot undo a change or fill a new search.
   Each measurement ends by two seconds, even in silence. Only answers
   to that lookup count, once each. Giving up frees the result for good.

   Steps in the browser
   - A opens the list. B hosts, C is another copy on A's PC.
   - b changes B's player count, r restarts B with a new session,
     c closes or opens C. q waits for the next query.
   - 1 through 9 and 0 deliver the first through tenth waiting replies.
     d delivers the first twice.
     m reopens the list, n loses the card and reopens on its return.
     Remaining packets arrive in order after the last step.
   - After each order let the network work for five seconds and try each join.

   Steps on a channel
   - The observer asks once for eight probes of one peer. It may give up
     and start a new channel. A reply can come twice, arrive out of order
     or miss the deadline.
   - t advances 100 ms, a abandons the channel and tries again. f or l
     delivers the first or last reply, d the first twice, x the first
     at the deadline.
   - After each order let the deadline pass and release the result.

   system_link_search_update and network_message_handle_search_reply use
   broadcasts alone. Only online_search_update asks for the descriptions
   of a list of targets by QoS. The port has no online service.

   Left for a decision
   Shortest steps   Why
   b q 3            A changed reply overtakes the first. The game uses one
                    search ID throughout, and the port cannot discard earlier
                    plain datagrams without losing unrelated messages.
   r q 3            A new session overtakes the last one's reply for the
                    same reason. The game matches the entire host address.
*/

namespace browser
{
using std::string;
using std::vector;

enum rule
{
	visible, current, older, former, chosen, timed_out, counted, released, rules
};
static const char *names[] = {
	"open games appear and silent ones go", "new searches start empty and refresh",
	"an overtaken description cannot replace a newer one", "an old session cannot displace a new one",
	"the join goes to the chosen host", "no answers at or past two seconds",
	"only replies to this lookup count, once each", "no live result after release"
};
static string first[rules], path;
static void expect(rule r, bool ok)
{
	if (!ok && first[r].empty())
		first[r] = path.empty() ? "(initial state)" : path;
}

/* Replay from a fresh transport. Each letter is one step. The two
   searches supply their own choices, state key and final checks. */
template<class Trial>
static void explore(const char *name, int depth)
{
	std::unordered_set<string> seen;
	vector<string> paths(1);
	size_t tried = 0;
	for (int length = 0; length <= depth; length++)
	{
		vector<string> next;
		for (const string &steps : paths)
		{
			path = steps;
			tried++;
			machine = 1;
			now = 10000;
			port_read_anew();
			XNetStartup(NULL);
			Trial trial;
			for (char step : steps)
				trial.move(step);
			if (seen.insert(trial.state()).second)
			{
				if (length < depth)
					for (char step : trial.choices())
						next.push_back(steps + step);
				trial.finish();
			}
			trial.end();
			XNetCleanup();
			expect(released, !port_key_in_use() && port_qos_socket < 0);
			for (auto lookup : port_lookups)
				expect(released, !lookup);
			for (const port_listener &listener : port_listeners)
				expect(released, !listener.used);
		}
		paths.swap(next);
	}
	printf("%s through %d steps: %zu sequences, %zu states\n", name, depth, tried, seen.size());
}

/* B and C broadcast the same title. The body stands in for the game's
   codec. Only the search ID, address, session and a changing detail matter. */
struct description
{
	XNADDR host;
	XNKID session;
	BYTE search, title, players;
};

struct row
{
	description game;
	unsigned received;
};

/* system_link_search_store_reply, restricted to listed public games
   in the same stage. None can replace another when all 32 slots fill. */
struct menu
{
	row rows[32];
	BYTE search;

	void open()
	{
		search++;
		memset(rows, 0, sizeof(rows));
	}

	void receive(const description &game)
	{
		if (game.search != search)
			return;
		row *slot = NULL;
		for (row &r : rows)
		{
			if (r.received && !memcmp(&r.game.host, &game.host, sizeof(game.host)))
			{
				slot = &r;
				break;
			}
			if (!slot && !r.received)
				slot = &r;
		}
		if (slot)
			*slot = {game, now};
	}

	void expire()
	{
		for (row &r : rows)
			if (r.received && now - r.received > 2000)
				r = row();
	}
};

/* Save each copy's broadcast routes when switching machines. Use a
   separate game socket per receiver for the port's duplicate check. */
struct copy
{
	port_neighbor neighbors[port_neighbor_room];
	port_allowance broadcasts;
	unsigned hello;
};
static copy copies[4];
static void select(BYTE to)
{
	memcpy(copies[machine].neighbors, port_neighbors, sizeof(port_neighbors));
	copies[machine].broadcasts = port_broadcasts;
	copies[machine].hello = port_hello_sent;
	machine = to;
	memcpy(port_neighbors, copies[to].neighbors, sizeof(port_neighbors));
	port_broadcasts = copies[to].broadcasts;
	port_hello_sent = copies[to].hello;
}

static bool reaches(BYTE to, unsigned port)
{
	return destination_port == base_of(to) + port &&
		(destination.address[3] == 255 || destination.address[3] == pc_of(to));
}

static packet sent_to[4];
static void route(const packet &p)
{
	unsigned port = port_read_be16(p.from.port) - base_of(machine);
	for (BYTE i = 1; i <= 3; i++)
		if (machine != i && reaches(i, port))
			sent_to[i] = p;
}

static void broadcast(const void *body, int size)
{
	BYTE all[ipv4_size] = { AF_INET };
	port_write_be16(all + ipv4_port_offset, 1001);
	memset(all + ipv4_address_offset, 255, 4);
	memset(sent_to, 0, sizeof(sent_to));
	sendto(game_socket + machine, (const char *)body, size, 0, (sockaddr *)all, sizeof(all));
}

static bool read(const packet &p, void *body, int size)
{
	incoming = p;
	BYTE from[ipv4_size] = {};
	int length = sizeof(from);
	int n = recvfrom(game_socket + machine, (char *)body, size, 0, (sockaddr *)from, &length);
	return n == size && length == ipv4_size && from[0] == AF_INET && port_read_be16(from + ipv4_port_offset) == 1001;
}

static void join(const description &game)
{
	XNKEY key = {};
	IN_ADDR secure = {};
	XNADDR back;
	XNKID session;
	XNetRegisterKey(&game.session, &key);
	expect(chosen, !XNetXnAddrToInAddr(&game.host, &game.session, &secure) &&
		!XNetInAddrToXnAddr(secure, &back, &session) && !memcmp(&back, &game.host, sizeof(back)) &&
		!memcmp(&session, &game.session, sizeof(session)));
	memset(sent_to, 0, sizeof(sent_to));
	BYTE host = game.host.abEnet[0];
	expect(chosen, !XNetConnect(secure) && sent_to[host].size &&
		port_read_le32(sent_to[host].frame.for_whom) == port_mark_of(&game.host) &&
		!memcmp(sent_to[host].frame.kid, &game.session, sizeof(session)));
	/* The game waits for the channel before sending its join request. */
	select(host);
	XNetQosListen(&game.session, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE);
	incoming = sent_to[host];
	port_probes_run();
	select(1);
	incoming = sent_to[1];
	port_probes_run();
	memset(sent_to, 0, sizeof(sent_to));
	expect(chosen, XNetGetConnectStatus(secure) == port_connected && send_game(secure, "join") == 4 &&
		sent_to[host].size == 4 && !sent_to[5 - host].size &&
		!memcmp(sent_to[host].frame.kid, &game.session, sizeof(session)) &&
		port_read_le32(sent_to[host].frame.for_whom) == port_mark_of(&game.host));
	XNetUnregisterInAddr(secure);
	XNetUnregisterKey(&game.session);
	XNetQosListen(&game.session, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE);
}

struct list
{
	menu screen;
	description host[4];
	vector<packet> replies;

	list() : screen(), host()
	{
		hold = route;
		memset(copies, 0, sizeof(copies));
		port_broadcasts = port_allowance();
		for (BYTE i : {2, 3})
		{
			select(i);
			XNetGetTitleXnAddr(&host[i].host);
			host[i].session.ab[0] = i;
			host[i].title = 'X';
			host[i].players = 1;
		}
		select(1);
		hello();
		screen.open();
		query();
	}

	/* The first base does not broadcast to the second base. C announces
	   itself on both, just as port_net_broadcast does on the host. */
	void hello()
	{
		select(3);
		sent_to[1] = packet();
		port_hello();
		select(1);
		if (sent_to[1].size)
		{
			incoming = sent_to[1];
			port_probes_run();
		}
	}

	void query()
	{
		broadcast(&screen.search, 1);
		packet questions[] = {sent_to[2], sent_to[3]};
		for (BYTE i : {2, 3})
		{
			select(i);
			BYTE id;
			if (read(questions[i - 2], &id, 1) && host[i].players)
			{
				description game = host[i];
				game.search = id;
				broadcast(&game, sizeof(game));
				if (sent_to[1].size)
				{
					if (i == 2)    /* a different program run for each new B */
						port_write_le32(sent_to[1].frame.sender + port_run_place, game.session.ab[0]);
					replies.push_back(sent_to[1]);
				}
			}
		}
		select(1);
	}

	void arrive(size_t index, bool twice = false)
	{
		packet p = replies[index];
		replies.erase(replies.begin() + index);
		description game;
		for (int i = 0; i <= int(twice); i++)
			if (read(p, &game, sizeof(game)))
			{
				for (const row &r : screen.rows)
					if (r.received && game.search == screen.search && !memcmp(&game.host, &r.game.host, sizeof(game.host)))
					{
						expect(former, game.session.ab[0] >= r.game.session.ab[0]);
						if (game.session.ab[0] == r.game.session.ab[0])
							expect(older, game.players >= r.game.players);
					}
				screen.receive(game);
				for (const row &r : screen.rows)
					if (r.received)
						expect(current, r.game.search == screen.search);
			}
	}

	/* Each refresh is the first possible millisecond past the interval. */
	void refresh()
	{
		now += 1501;
		hello();
		screen.expire();
		query();
	}

	string choices() const
	{
		string options = "bcqrmn";
		if (!replies.empty())
			options += 'd';
		/* Two replies per query, at most ten before the fifth step. */
		for (size_t i = 0; i < replies.size(); i++)
			options += i == 9 ? '0' : char('1' + i);
		return options;
	}

	void move(char step)
	{
		switch (step)
		{
		case 'b': host[2].players++; break;
		case 'c':
			if (!host[3].players)
				host[3].session.ab[0] += 4;
			host[3].players = !host[3].players;
			break;
		case 'q': refresh(); break;
		case 'r':
			copies[2] = copy();
			host[2].session.ab[0] += 4;
			host[2].players = 1;
			break;
		case 'n':
			card_down = true;
			expect(visible, !XNetGetEthernetLinkStatus());
			XNetCleanup();
			card_down = false;
			expect(visible, XNetGetEthernetLinkStatus() != 0);
			XNetStartup(NULL);
			replies.clear();             /* packets lost with the card */
			/* fall through to reopening the menu */
		case 'm': screen.open(); query(); break;
		case 'd': arrive(0, true); break;
		default: arrive(step == '0' ? 9 : step - '1'); break;
		}
	}

	string state() const
	{
		/* Packet numbers are unique and no rate or capacity limit is
		   reached here. Ages are in query intervals. The search ID,
		   host and session identify each reply apart from player count. */
		string key;
		key += char(screen.search);
		for (int i : {2, 3})
			key += char(port_find_neighbor(&host[i].host, (const BYTE *)&host[i].host.ina) != NULL);
		key += char((now - copies[3].hello) / 1501);
		for (int i : {2, 3})
		{
			key += char(host[i].players);
			key += char(host[i].session.ab[0]);
		}
		for (int i = 0; i < 2; i++)
		{
			const row &r = screen.rows[i];
			key += char(r.received ? 1 + (now - r.received) / 1501 : 0);
			key += char(r.game.host.abEnet[0]);
			key += char(r.game.players);
			key += char(r.game.session.ab[0]);
		}
		for (const packet &p : replies)
		{
			description game;
			memcpy(&game, p.body, sizeof(game));
			key += char(game.search);
			key += char(game.host.abEnet[0]);
			key += char(game.players);
			key += char(game.session.ab[0]);
		}
		return key;
	}

	void drain()
	{
		while (!replies.empty())
			arrive(0);
	}

	void finish()
	{
		drain();
		for (int i = 0; i < 3; i++)
		{
			refresh();
			drain();
		}
		now += 497;
		screen.expire();
		int found[4] = {};
		for (const row &r : screen.rows)
			if (r.received)
			{
				BYTE i = r.game.host.abEnet[0];
				found[i]++;
				expect(current, r.game.players == host[i].players &&
					r.game.session.ab[0] == host[i].session.ab[0]);
				join(r.game);
			}
		for (int i : {2, 3})
			expect(visible, found[i] == int(host[i].players != 0));
	}

	void end() { hold = NULL; }
};

/* A measures B. Capture the real probes and have the listener answer
   immediately, then vary delivery to A.
   A new channel starts a fresh lookup even if B is the same machine. */
struct answer
{
	packet wire;
	int attempt;
};

struct measurement
{
	XNADDR target;
	XNQOS *result;
	unsigned start;
	int attempt, sent_count, received;
	vector<answer> replies;

	measurement() : result(NULL), attempt(0)
	{
		now = 0xfffffc00u;      /* the two-second wait crosses clock wrap */
		machine = 2;
		XNetGetTitleXnAddr(&target);
		XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE);
		machine = 1;
		begin();
	}

	void answer_probe()
	{
		if (result && result->axnqosinfo[0].cProbesXmit > sent_count)
		{
			expect(counted, outgoing.frame.kind == PORT_NET_FRAME_QOS_PROBE && reaches(2, 1002) &&
				outgoing.body[5] == sent_count);
			sent_count++;
			machine = 2;
			incoming = outgoing;
			port_probes_run();
			machine = 1;
			expect(counted, outgoing.frame.kind == PORT_NET_FRAME_QOS_REPLY && reaches(1, 1002));
			replies.push_back({outgoing, attempt});
		}
	}

	void begin()
	{
		start = now;
		attempt++;
		received = sent_count = 0;
		const XNADDR *address = &target;
		const XNKID *session = &kid;
		XNKEY key = {};
		const XNKEY *keys = &key;
		expect(counted, !XNetQosLookup(1, &address, &session, &keys, 0, 0, 0, 8, 16384, 0, 0, &result));
		answer_probe();
		expect(counted, sent_count == 1);
	}

	void release()
	{
		expect(released, !XNetQosRelease(result) && !live_blocks);
		result = NULL;
		for (auto lookup : port_lookups)
			expect(released, !lookup);
	}

	string choices() const
	{
		if (!result || !result->cxnqosPending)
			return "";
		string options = "ta";
		if (!replies.empty())
			options += "fdx";
		if (replies.size() > 1)
			options += "l";
		return options;
	}

	void move(char step)
	{
		if (step == 'a')
		{
			release();
			begin();
			return;
		}
		if (step == 't')
			now += 100;
		else if (step == 'x')
		{
			now = start + 2000;
			incoming = replies.front().wire;
		}
		else
		{
			size_t index = step == 'l' ? replies.size() - 1 : 0;
			answer reply = replies[index];
			replies.erase(replies.begin() + index);
			if (reply.attempt == attempt)
				received++;
			if (step == 'd')
				deliver(reply.wire);
			incoming = reply.wire;
		}
		XNetGetEthernetLinkStatus();
		answer_probe();
		if (result)
		{
			const XNQOSINFO &info = result->axnqosinfo[0];
			expect(step == 'x' ? timed_out : counted, info.cProbesRecv == received);
			expect(timed_out, bool(result->cxnqosPending) == (now - start < 2000 && received < 8));
		}
	}

	string state() const
	{
		string key;
		/* A lookup ID matters only for equality with this attempt.
		   At these depths each step t starts a round until the eighth.
		   Round trips do not affect later sends or acceptance. */
		key += char((now - start) / 100);
		key += char(sent_count);
		key += char(received);
		for (const answer &a : replies)
			key += char(a.wire.body[5] + (a.attempt == attempt ? 0 : 8));
		return key;
	}

	void finish()
	{
		now = start + 2000;
		XNetGetEthernetLinkStatus();
		if (result)
		{
			const XNQOSINFO &info = result->axnqosinfo[0];
			expect(timed_out, !result->cxnqosPending && (info.bFlags & XNET_XNQOSINFO_COMPLETE) &&
				!(info.bFlags & XNET_XNQOSINFO_PARTIAL_COMPLETE));
			expect(counted, bool(info.bFlags & XNET_XNQOSINFO_TARGET_CONTACTED) == bool(info.cProbesRecv));
		}
	}

	void end()
	{
		release();
		for (const answer &a : replies)
			deliver(a.wire);             /* also run under AddressSanitizer */
		XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE);
	}
};

/* Check both edges of the deadline, including a poll which starts
   just in time and reads the packet a millisecond later. */
static void boundaries()
{
	for (int delay : {0, 1})
	{
		machine = 1;
		XNetStartup(NULL);
		measurement probe;
		now = probe.start + 1999;
		read_delay = delay;
		deliver(probe.replies.front().wire);
		read_delay = 0;
		check(probe.result && probe.result->axnqosinfo[0].cProbesRecv == 1 - delay &&
			probe.result->cxnqosPending == DWORD(1 - delay), "receipt before and at two seconds");
		probe.end();
		XNetCleanup();
	}
	XNetStartup(NULL);
	measurement probe;
	for (int i = 0; i < 7; i++)
		probe.move('t');
	check(probe.replies.size() == 8, "all eight probes have replies to deliver");
	for (int i = 0; i < 8 && !probe.replies.empty(); i++)
		probe.move('l');
	check(probe.result && !probe.result->cxnqosPending && probe.result->axnqosinfo[0].cProbesRecv == 8 &&
		probe.result->axnqosinfo[0].wRttMinInMsecs == 0 && probe.result->axnqosinfo[0].wRttMedInMsecs == 300,
		"all eight probes answered in reverse order finish at once with the lower median");
	probe.end();
	XNetCleanup();
}

/* B can reply from its second card or from a route learned by hello.
   Neither address appears in the probe header. A router between the two
   can also give the reply another port. */
static void other_routes()
{
	const BYTE card[] = { 198, 51, 100, 2 }, learned[] = { 192, 0, 2, 9 };
	for (const BYTE *route : {card, learned})
	{
		XNetStartup(NULL);
		measurement probe;
		if (route == learned)
			deliver(hello_from(learned, 1));
		packet reply = probe.replies.front().wire;
		memcpy(reply.from.address, route, 4);
		reply.from.port[1]++;
		deliver(reply);
		check(probe.result && probe.result->axnqosinfo[0].cProbesRecv == 1,
			"an answer can come from another known card, and by a router from another port");
		probe.end();
		XNetCleanup();
	}
}

static void crowded()
{
	machine = 1;
	XNetStartup(NULL);
	menu screen = {};
	hold = route;
	screen.open();
	description game = {};
	game.search = screen.search;
	game.players = 1;
	for (BYTE i = 2; i <= 34; i++)
	{
		machine = i;
		XNetGetTitleXnAddr(&game.host);
		game.session.ab[0] = i;
		port_broadcasts = port_allowance();
		broadcast(&game, sizeof(game));
		machine = 1;
		description received = {};
		check(read(sent_to[1], &received, sizeof(received)), "a broadcast reaches the full list");
		screen.receive(received);
	}
	for (int i = 0; i < 32; i++)
		check(screen.rows[i].game.session.ab[0] == i + 2, "a full list keeps equal-stage games");
	now += 2000;
	screen.expire();
	check(screen.rows[0].received != 0, "two seconds exactly still count");
	now++;
	screen.expire();
	screen.receive(game);
	check(screen.rows[0].game.session.ab[0] == 34 && !screen.rows[1].received,
		"the next refresh can use a vacated slot");
	hold = NULL;
	XNetCleanup();
}

static void search()
{
	list_of_games_test = true;
	kid.ab[0] = 37;
	crowded();
	boundaries();
	other_routes();
	explore<list>("System Link", 5);
	explore<measurement>("QoS", 8);
	for (int r = 0; r < rules; r++)
	{
		const char *left = r == older ? "bq3" : r == former ? "rq3" : "";
		if (!first[r].empty())
			printf("%s%s: %s\n", *left ? "Game limit: " : "", names[r], first[r].c_str());
		check(first[r] == left, names[r]);
	}
}
}
