/* Included by connection_test.cpp. Replay the same actions with each kind
   of copy (copies), which differ in what they put on the wire. Pair sends
   by the step that caused them. If only one replay retries, delivering that
   retry leaves the others alone. Search breadth first for shortest examples. */
#include <string>
#include <unordered_set>
#include <vector>

namespace orders
{
enum action { call, send, leave, crash, look, once, twice, drop, fifth, second, four };
struct step
{
	action what;
	int at, cause, kind;
	step(action what, int at = 0, int cause = 0, int kind = 0) :
		what(what), at(at), cause(cause), kind(kind) {}
};
typedef std::vector<step> path;

/* The copies that play. Copies without marks stand for two new ones with an
   older one among them too: that one sends no mark and reads none. */
enum copies { no_numbers, no_marks, marks, kinds };
static const char *copies_names[] = { "zero", "numbered", "marked" };

enum rule { connect, exchange, opens, reopen, old_close, missed_close, still_here, back_again, same_run, old_run, rules };
static const char *names[] = {
	"both connected within five seconds", "messages both ways",
	"a message of the present visit opens the channel",
	"nothing before a close reconnects", "an overtaken close ends nothing",
	"current close noticed immediately", "gone after 130 seconds",
	"a machine that fell over and is back is noticed when it looks for games",
	"looking for games in the same run ends nothing",
	"a late word of the run before ends nothing"
};

struct player
{
	bool wants, gone;
	unsigned crashed;
	int visit, sent;             /* both increase even across a program crash */
	int retired, latest;         /* highest visit closed and latest message or accepted answer from the other */
	unsigned counter;            /* the port's own counter while the other machine runs */
	int run, heard;              /* how often its program was started, and the run of the other that it heard last */
	bool looks;                  /* it looked for games in this run */
};

struct datagram
{
	packet wire;
	int from, visit, order, cause, run;
	unsigned time, counter;
};

static player side[3];
static IN_ADDR other[3];
static port_association *channel[3], initial[3];
static std::vector<datagram> held;
static int turn;
static copies playing;
static bool delayed, broken[rules];

static void capture(const packet &p)
{
	player &sender = side[machine];
	datagram d = { p, machine, sender.visit, ++sender.sent, turn, sender.run, now, port_sequence };
	if (playing == no_numbers)
		port_write_le16(d.wire.frame.sequence, 0);
	held.push_back(d);
}

/* A search or a hello of the current machine: what tells the others that a
   copy is here. The test starts the program, so it writes the mark. */
/* The machines remember marks from one replay to the next, so each replay has marks of its own. */
static DWORD first_mark;
static packet a_hello(int run)
{
	packet p = {};
	port_frame_start(&p.frame, PORT_NET_FRAME_HELLO, NULL, NULL);
	port_write_le32(p.frame.sender + port_run_place, playing == marks ? first_mark + run : 0);
	p.body[0] = 1;                       /* it asks for no answer */
	p.size = 1;
	p.from.family = PORT_NET_FAMILY_IPV4;
	port_net_title(p.from.address, NULL);
	return p;
}

static void select_machine(int at)
{
	side[machine].counter = port_sequence;
	machine = at;
	port_sequence = side[at].counter;
}

static void reset()
{
	now = 10000;
	delayed = false;
	next_id = port_sequence = 0;
	machine = 1;
	held.clear();
	port_read_anew();
	memset(broken, 0, sizeof(broken));
	for (int i = 1; i <= 2; i++)
	{
		*channel[i] = initial[i];
		side[i] = player();
		side[i].visit = side[i].run = side[i].heard = 1;
	}
	first_mark += 100;
	/* Before anything happens each has heard the other. */
	for (int i = 1; i <= 2; i++)
	{
		machine = i;
		packet p = a_hello(1);
		machine = 3 - i;
		incoming = p;
		port_probes_run();
	}
	machine = 1;
}

/* The machines share the key and listener tables. Poll each association
   under its own name only. A caller whose ten seconds ran out has given
   up that address, as in network_observer_channel_check_connect. */
static void advance(unsigned ms)
{
	now += ms;
	port_read_anew();
	for (int i = 1; i <= 2; i++)
	{
		select_machine(i);
		port_association &peer = *channel[3 - i];
		bool asked = peer.asked;
		peer.asked = false;
		bool pending = channel[i]->status == port_pending;
		port_update_connections();
		if (pending && channel[i]->status == port_lost)
			side[i].wants = false;
		peer.asked = asked;
	}
}

static void arrive(datagram d)
{
	int to = 3 - d.from;
	player &here = side[to];
	if (here.gone)
		return;
	if (now - d.time >= 3000)
		delayed = true;
	select_machine(to);
	const packet &p = d.wire;
	int kind = p.frame.kind;
	DWORD before = XNetGetConnectStatus(other[to]);
	incoming = p;
	if (kind == PORT_NET_FRAME_SECURE)
	{
		char message[8];
		BYTE from[ipv4_size] = {};
		int size = sizeof(from);
		if (recvfrom(game_socket, message, sizeof(message), 0, (sockaddr *)from, &size) != 4 ||
			memcmp(message, "play", 4) || memcmp(from + ipv4_address_offset, &other[to].s_addr, 4))
			broken[exchange] = true;
	}
	else
		port_probes_run();
	DWORD after = XNetGetConnectStatus(other[to]);
	if (kind == PORT_NET_FRAME_HELLO)
	{
		if (d.run > here.heard && before == port_connected && after == port_connected)
			broken[back_again] = true;
		if (d.run == here.heard && before != after)
			broken[same_run] = true;
		if (d.run < here.heard && before != after)
			broken[old_run] = true;
		if (before == port_connected && after == port_lost)
			here.wants = false;          /* the game lets the old player go */
		if (d.run > here.heard)
			here.heard = d.run;
		return;
	}
	/* The game answers a join only on an open channel. */
	if (kind == PORT_NET_FRAME_SECURE && d.visit == side[d.from].visit && d.visit > here.retired && after != port_connected)
		broken[opens] = true;
	if (kind == PORT_NET_FRAME_CLOSE)
	{
		if (d.order < here.latest && (before == port_connected || before == port_pending) && after == port_lost)
			broken[old_close] = true;
		if (side[d.from].gone && d.visit == side[d.from].visit && after == port_connected)
			broken[missed_close] = true;
		/* A current close ends an open conversation. A question still
		   awaiting its first answer remains a request to connect. */
		if (d.order >= here.latest && before == port_connected)
			here.wants = false;
		if (d.visit > here.retired)
			here.retired = d.visit;
	}
	else if (d.visit <= here.retired && before != port_connected && after == port_connected)
		broken[reopen] = true;
	bool answered = kind == PORT_NET_FRAME_QOS_REPLY && before == port_pending && after == port_connected;
	if ((kind == PORT_NET_FRAME_SECURE || answered) && d.order > here.latest)
		here.latest = d.order;
}

static void move(step s)
{
	int i = s.at;
	player &here = side[i];
	switch (s.what)
	{
	case crash:
		select_machine(i);
		here.crashed = now;
		here.gone = true;
		here.wants = here.looks = false;
		here.run++;
		port_sequence = 0;
		*channel[i] = initial[i];
		break;
	case look:
		select_machine(i);
		here.looks = true;
		capture(a_hello(here.run));
		break;
	case call:
	case send:
		select_machine(i);
		if (here.gone)
		{
			here.visit++;
			here.crashed = 0;
			here.gone = false;
			XNetXnAddrToInAddr(i == 1 ? &peer : &own, &kid, &other[i]);
		}
		here.wants = true;
		if (s.what == call)
			XNetConnect(other[i]);
		else if (send_game(other[i], "play") != 4)
			broken[exchange] = true;
		break;
	case leave:
		select_machine(i);
		XNetUnregisterInAddr(other[i]);
		here.gone = true;
		here.wants = false;
		break;
	case once:
	case twice:
	case drop:
		for (size_t j = 0; j < held.size(); j++)
			if (held[j].from == i && held[j].cause == s.cause)
			{
				datagram d = held[j];
				held.erase(held.begin() + j);
				if (s.what != drop)
					arrive(d);
				if (s.what == twice)
				{
					/* Both copies of a probe can generate an answer.
					   Let either answer arrive first. */
					turn = -turn;
					arrive(d);
					turn = -turn;
				}
				break;
			}
		break;
	default:
		advance(s.what == fifth ? 200 : s.what == second ? 1000 : 4000);
	}
}

static void drain()
{
	/* Answers join the end of this same queue. */
	for (size_t i = 0; i < held.size(); i++)
		arrive(held[i]);
	held.clear();
}

static bool connected()
{
	return XNetGetConnectStatus(other[1]) == port_connected && XNetGetConnectStatus(other[2]) == port_connected;
}

/* Restore reliable delivery after every prefix. Let the port send the
   retries and keepalives itself. A departed machine cannot answer them. */
static void finish()
{
	drain();
	if (side[1].wants && side[2].wants)
	{
		for (int ms = 0; ms < 5000 && !connected(); ms += 250)
		{
			advance(250);
			drain();
		}
		if (!connected())
			broken[connect] = true;
		for (int i = 1; i <= 2; i++)
		{
			select_machine(i);
			if (send_game(other[i], "play") != 4 || held.size() != 1)
				broken[exchange] = true;
			drain();
		}
	}
	if (side[1].gone != side[2].gone)
	{
		int staying = side[1].gone ? 2 : 1;
		for (int seconds = 0; seconds < 130 && XNetGetConnectStatus(other[staying]) == port_connected; seconds += 5)
		{
			advance(5000);
			drain();
		}
		if (XNetGetConnectStatus(other[staying]) == port_connected)
			broken[still_here] = true;
	}
}

static const char *kind_name(int kind)
{
	switch (kind)
	{
	case PORT_NET_FRAME_QOS_PROBE: return "probe";
	case PORT_NET_FRAME_QOS_REPLY: return "answer";
	case PORT_NET_FRAME_CLOSE: return "close";
	case PORT_NET_FRAME_HELLO: return "search";
	default: return "game";
	}
}

static void print_path(const path &steps)
{
	static const char *verbs[] = { "calls", "sends", "closes", "crashes", "is back and looks for games",
		"arrives", "arrives twice", "lost", "0.2 s", "1 s", "4 s" };
	for (step s : steps)
	{
		if (s.kind)
			printf(" %c's %s (step %d%s)", 'A' + s.at - 1, kind_name(s.kind), abs(s.cause),
				s.cause < 0 ? ", second copy" : "");
		else if (s.at)
			printf(" %c", 'A' + s.at - 1);
		printf(" %s,", verbs[s.what]);
	}
	puts(" reliable delivery");
}

static void replay(const path &steps, copies kind)
{
	playing = kind;
	reset();
	turn = 0;
	for (step s : steps)
	{
		turn++;
		move(s);
	}
	side[machine].counter = port_sequence;
}

/* One route, fixed key and payload. No route choice or table eviction
   can depend on use times. All waits are multiples of 200 ms, IDs are
   repeated bytes and counters stay below 256 at the depths searched.
   Only state comparison needs the port's counters. All checks use
   the test's send order and visits, even across a restart. */
static void state(std::string &key)
{
	key += char(next_id);
	key += char(delayed);
	for (bool bad : broken)
		key += char(bad);
	for (int i = 1; i <= 2; i++)
	{
		const player &a = side[i];
		const port_association &c = *channel[i];
		key += char(a.wants);
		key += char(a.gone);
		key += char(a.crashed ? 1 + (now - a.crashed) / 200 : 0);
		key += char(a.visit);
		key += char(a.sent);
		key += char(a.retired);
		key += char(a.latest);
		key += char(a.counter);
		key += char(a.run);
		key += char(a.heard);
		key += char(a.looks);
		key += char(c.asked);
		key += char(c.status);
		key += char(c.probe_id);
		for (const port_send_mark &mark : {c.last_message, c.last_close})
		{
			key += char(mark.number);
			key += char(mark.number ? (now - mark.time) / 200 : 0);
		}
		key += char(c.status == port_pending || c.status == port_connected ? (now - c.contact_time) / 200 : 0);
		key += char(c.status == port_pending || c.status == port_connected ? (now - c.probe_time) / 200 : 0);
	}
	key += char(held.size());
	for (const datagram &d : held)
	{
		key += char(d.from);
		key += char(d.visit);
		key += char(d.order);
		key += char(d.cause);
		key += char(d.run);
		key += char((now - d.time) / 200);
		key += char(d.wire.frame.kind);
		key += char(d.counter);
		key += char(d.wire.body[0]);
	}
}

static void choices(path &options)
{
	for (int i = 1; i <= 2; i++)
	{
		/* A fresh program can call or send after at least three
		   seconds down. A normal return can be immediate. */
		if (side[i].crashed && now - side[i].crashed < 3000)
			continue;
		if (side[i].run > 1 && !side[i].looks)
			options.push_back({look, i});
		if (!side[i].wants || channel[i]->status == port_lost)
			options.push_back({call, i});
		if (channel[i]->status != port_lost)
			options.push_back({send, i});
		if (!side[i].gone && channel[i]->status != port_idle)
			options.push_back({leave, i});
		if (!side[i].gone && (side[i].sent || side[i].latest))
			options.push_back({crash, i});
	}
	for (const datagram &d : held)
		for (action what : {once, twice, drop})
			options.push_back({what, d.from, d.cause, d.wire.frame.kind});
	for (action wait : {fifth, second, four})
		options.push_back({wait});
}

/* Longer cases use the same network as the search. */
static void long_runs()
{
	/* B finishes loading just before A gives up. Their probes cross.
	   Quiet clients must keep answering each other for a whole match. */
	playing = marks;
	reset();
	move({call, 1});
	for (int i = 0; i < 39; i++)
	{
		held.clear();
		advance(250);
	}
	move({call, 2});
	drain();
	check(connected(), "both calls succeed after one machine takes 9.75 seconds to load");
	for (int i = 0; i < 130; i++)
	{
		advance(1000);
		drain();
	}
	check(connected() && side[2].sent >= 10, "a quiet pair exchanges probes and answers for 130 seconds");

	move({crash, 2});
	advance(4000);
	move({call, 2});
	drain();
	check(connected(), "a restarted peer can connect with its counter back at one");
	move({send, 2});
	drain();
	check(channel[1]->contact_time == now, "traffic after restart counts immediately");
	move({leave, 2});
	held.clear();                        /* lose the close */
	for (int i = 0; i < 129; i++)
	{
		advance(1000);
		drain();
	}
	check(channel[1]->status == port_connected, "a lost close gives the silent peer 129 seconds");
	advance(1000);
	check(channel[1]->status == port_lost, "outgoing probes cannot keep the absent player connected");

	/* The same with a program that is back while the channel is open. Its
	   search ends the old channel in the frame that reads it, once, and the
	   new one opens. Copies without marks take the new run for the old one. */
	for (int kind = no_marks; kind <= marks; kind++)
	{
		replay({{send, 1}, {send, 2}}, copies(kind));
		drain();
		move({crash, 2});
		advance(4000);
		move({look, 2});
		drain();
		check(channel[1]->status == (kind == marks ? port_lost : port_connected),
			kind == marks ? "a program that is back ends its old channel at once" : "an older copy's old channel stays open");
		move({send, 1});
		move({call, 2});
		move({send, 2});
		drain();
		check(connected() && !broken[exchange], "and the machine is connected again");
		capture(a_hello(side[2].run));
		drain();
		check(connected() && !broken[same_run], "its next hello ends nothing");
	}

	/* A close delivered just inside the window may have taken the
	   slower route. A new message has already opened the channel. */
	replay({{send, 1}, {leave, 1}, {send, 1}, {once, 1, 3}}, marks);
	advance(2999);
	drain();
	check(channel[2]->status == port_connected && !broken[old_close] && !broken[exchange],
		"a game message overtaking the close protects the new channel");

	/* Check a pending call against both versions of the close. */
	path crossed = {{call, 1}, {leave, 1}, {call, 2}, {once, 1, 2}};
	replay(crossed, no_numbers);
	check(channel[2]->status == port_lost, "a zero close retains the old pending rule");
	replay(crossed, marks);
	check(channel[2]->status == port_pending, "a numbered close leaves the question outstanding");

	/* B drops the channel and stays in the session, so it still answers A's
	   question of every half minute. The answer overtakes the close. */
	replay({{send, 1}, {send, 2}}, marks);
	drain();
	advance(30000);
	datagram question = {};
	for (const datagram &d : held)
		if (d.from == 1 && d.wire.frame.kind == PORT_NET_FRAME_QOS_PROBE)
			question = d;
	held.clear();
	move({leave, 2});
	side[2].gone = false;
	check(question.from == 1 && held.size() == 1, "a quiet open channel is asked about after half a minute");
	arrive(question);
	datagram close = held.front(), answer = held.back();
	held.clear();
	arrive(answer);
	arrive(close);
	check(answer.wire.frame.kind == PORT_NET_FRAME_QOS_REPLY && channel[1]->status == port_lost,
		"the answer to such a question does not hide the close before it");

	/* Read the close from the second visit, then the first close and
	   messages from both visits. Neither message may undo either close. */
	replay({{send, 1}, {leave, 1}, {send, 1}, {leave, 1}, {once, 1, 4}, {once, 1, 2}}, marks);
	drain();
	check(side[2].retired == 2 && !broken[reopen] && !broken[exchange] && channel[2]->status != port_connected,
		"all earlier visits stay closed while the messages arrive");
}

/* Union of the actions available in any replay. */
static void extend(std::vector<path> &next, const path &steps, const path &options)
{
	for (size_t j = 0; j < options.size(); j++)
	{
		step s = options[j];
		size_t k = 0;
		while (k < j && (s.what != options[k].what || s.at != options[k].at || s.cause != options[k].cause))
			k++;
		if (k == j)
		{
			next.push_back(steps);
			next.back().push_back(s);
		}
	}
}

/* How many sequences broke each rule with each kind of copy, then the same
   for those in which nothing took three seconds to arrive. */
struct tally
{
	int all[kinds][rules], recent[kinds][rules];
	int only_newer;              /* failed to connect with one kind of copy and not with the kind before it */
};

static void judge(tally &count, const path &steps)
{
	bool stuck = false;
	for (int kind = marks; kind >= no_numbers; kind--)
	{
		if (kind != marks)
			replay(steps, copies(kind));
		finish();
		if (stuck && !broken[connect] && ++count.only_newer == 1)
		{
			printf("Only %s callers failed to connect:", copies_names[kind + 1]);
			print_path(steps);
		}
		stuck = broken[connect];
		for (int r = 0; r < rules; r++)
		{
			if (!broken[r])
				continue;
			bool first = ++count.all[kind][r] == 1;
			if (!delayed && ++count.recent[kind][r] == 1)
				first = true;
			if (first)
			{
				printf("%s, %s (%zu steps):", copies_names[kind], names[r], steps.size());
				print_path(steps);
			}
		}
	}
}

static void report(const tally &count, int depth)
{
	const auto &all = count.all, &recent = count.recent;
	printf("%9s %9s %9s %9s %9s %9s   rule broken (last three columns with all deliveries under 3 s)\n",
		"zero", "numbered", "marked", "zero", "numbered", "marked");
	for (int r = 0; r < rules; r++)
	{
		printf("%9d %9d %9d %9d %9d %9d   %s\n", all[no_numbers][r], all[no_marks][r], all[marks][r],
			recent[no_numbers][r], recent[no_marks][r], recent[marks][r], names[r]);
		check(!recent[marks][r], names[r]);
		check(r == back_again || !recent[no_marks][r], "an older copy among the machines breaks no other rule");
		/* A close from before a crash that takes more than three seconds can
		   still stand before the first message after it. The next one opens. */
		if (r != opens)
			check(all[no_marks][r] <= all[no_numbers][r], "no rule is broken more often with the numbers");
		check(all[marks][r] <= all[no_marks][r], "no rule is broken more often with the marks");
	}
	check(!count.only_newer, "no sequence leaves only newer callers stuck");
	if (depth >= 4)
		check(recent[no_numbers][connect] && recent[no_numbers][reopen] && recent[no_numbers][old_close],
			"the zero run finds all three faults");
	if (depth >= 5)
		check(recent[no_marks][back_again] > 0, "without marks a machine that is back is not noticed");
}

static void start_machines()
{
	XNKEY key = {};
	XNetStartup(NULL);
	XNetRegisterKey(&kid, &key);
	XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE);
	for (int i = 1; i <= 2; i++)
	{
		machine = i;
		XNetXnAddrToInAddr(i == 1 ? &peer : &own, &kid, &other[i]);
		channel[i] = port_find_secure(other[i].s_addr);
		initial[i] = *channel[i];
	}
	port_run_of_program();               /* its random number is drawn before the steps are counted */
	hold = capture;
}

static void search(int depth)
{
	start_machines();
	long_runs();
	tally count = {};
	std::unordered_set<std::string> seen;
	std::vector<path> paths(1);
	size_t tried = 0;
	for (int length = 0; length <= depth; length++)
	{
		std::vector<path> next;
		for (const path &steps : paths)
		{
			tried++;
			std::string state_key;
			state_key.reserve(256);
			path options;
			for (int kind = no_numbers; kind < kinds; kind++)
			{
				replay(steps, copies(kind));
				state(state_key);
				if (length < depth)
					choices(options);
			}
			if (!seen.insert(std::move(state_key)).second)
				continue;
			if (length < depth)
				extend(next, steps, options);
			judge(count, steps);
		}
		paths.swap(next);
		printf("Through %d steps: %zu sequences, %zu distinct triples\n", length, tried, seen.size());
		fflush(stdout);
	}
	report(count, depth);
	hold = NULL;
	XNetCleanup();
}
}

/* Two sessions can hold the same peer. A and B register keys, a and b
   release them, 1 and 2 look up the peer under each key. Only the last
   release of every key used for the peer may retire its address. */
static void registrations()
{
	std::unordered_set<std::string> seen;
	std::vector<std::string> paths(1);
	XNKID keys[2] = {kid, kid};
	keys[1].ab[0]++;
	XNKEY key = {};
	kept = 0;
	for (size_t i = 0; i < paths.size(); i++)
	{
		std::string path = paths[i];
		XNetStartup(NULL);
		int uses[2] = {}, active = 0;
		bool linked[2] = {}, ok = true;
		IN_ADDR peer_id = {};
		for (char action : path)
		{
			int k = action == 'B' || action == 'b' || action == '2';
			if (action == 'A' || action == 'B')
			{
				ok &= !XNetRegisterKey(&keys[k], &key);
				uses[k]++;
			}
			else if (action == 'a' || action == 'b')
			{
				ok &= !XNetUnregisterKey(&keys[k]);
				if (!--uses[k])
				{
					linked[k] = false;
					active = 1 - k;
				}
			}
			else
			{
				IN_ADDR id = {};
				ok &= !XNetXnAddrToInAddr(&peer, &keys[k], &id);
				if (linked[0] || linked[1])
					ok &= id.s_addr == peer_id.s_addr;
				peer_id = id;
				active = k;
				linked[k] = true;
			}
		}
		XNKID back = {};
		bool known = !XNetInAddrToXnAddr(peer_id, NULL, &back);
		ok &= known == (linked[0] || linked[1]) && (!known || back.ab[0] == keys[active].ab[0]);
		ok &= bool(kept) == (uses[0] || uses[1]);
		XNetCleanup();
		if (!ok || kept)
		{
			printf("Key registrations: %s then cleanup\n", path.empty() ? "start" : path.c_str());
			check(false, "an address and the local card stay until their last user leaves");
			return;
		}
		std::string state = {char(uses[0]), char(uses[1]), char(linked[0]), char(linked[1]), char(active)};
		if (path.size() < 6 && seen.insert(state).second)
			for (int k = 0; k < 2; k++)
			{
				paths.push_back(path + "AB"[k]);
				if (uses[k])
				{
					paths.push_back(path + "ab"[k]);
					paths.push_back(path + "12"[k]);
				}
			}
	}
	printf("Key registrations through 6 steps: %zu sequences\n", paths.size());
}
