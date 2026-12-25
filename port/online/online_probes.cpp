/* port: the native networking's quality-of-service probes between machines, and
   the word that a copy is here (README.md, "The native families"). */

#ifdef PORT_ONLINE_NATIVE

#include "online_native.h"

/* ---- quality-of-service probes ------------------------------------------
   The callers (network_qos.cpp, and the users named in xtl_net.h):
   - network_session_set_key 0x5fb00 starts listening under a session's key
     (flag 1) and network_session_release_key 0x5fb60 stops (0x10), reading
     neither result. session_listing_update_probe_reply 0x731d0 starts (1, and goes on only on
     0), then hands over the data to answer with (5: up to 0x3fc bytes, its
     buffer, which is also transport_start_network_libraries's cfgQosDataLimitDiv4 of 0xff
     times 4) and the rate (9), so 4 marks the data and 8 the rate.
   - qos_lookup 0x7b4c0 probes up to 64 machines (console address, key
     identifier, key): 8 probes each for a channel's machine
     (network_observer_channel_probe 0x77480), none for a session's data
     (session_state_joining_update_lookup 0x6f4b0); it keeps the result only on 0. The game then
     reads the result itself, with no call: the count still pending
     (qos_is_complete 0x7b6c0), then each target's flags, probe counts,
     round trips, rates and data (qos_target_status 0x7b720,
     qos_target_result 0x7b7b0). It never waits for one without a limit of
     its own except session_state_joining_update_lookup, which waits for the pending count to
     reach 0, so every target must complete. qos_release 0x7b650 releases
     a result and forgets it on 0.
   Natively the port answers probes itself: one host socket per process,
   on the game port 1002 (one the game does not use) plus the base, both
   sends the probes and answers them, with the port's header (kinds
   QOS_PROBE and QOS_REPLY; the key identifier says whose listener is
   asked). A machine answers a probe when it listens under that key, with
   the data and rate it was given. All of it happens whenever the game
   polls the link (transport_update 0x8d7e0 does so every frame) or starts
   a probe.
   A lookup's probes to a target go out over port_qos_send_time
   milliseconds, not at once: sent together they would all meet the same
   moment of the network, and one short gap in it would lose them all.
   Each asks for the session's data until it has come. A lookup of no
   probes wants the data alone (the invitation fails without it, and a
   search drops the session): it asks every port_qos_ask_time milliseconds
   until the machine has answered with it, or that it has none. A target
   completes when every probe is answered, or port_qos_wait after the
   lookup, contacted or not, and its result is right as far as it goes
   before that: online_search_update 0xb3200 reads one at the first answer and
   again at the end. A probe's round trip is from its own sending to the
   frame its answer is read in, so it includes up to a frame at each end
   (the one user of the median, network_session_get_member_latency 0x64480, clamps it to 50 to 2000
   ms). The port measures no bandwidth: a result gives the
   lookup's own rate upstream and the rate the target set downstream (the
   game only shows them, parse_qos 0x22d85f). XNetQosServiceLookup, the
   online service's probe, reaches no one: its result is complete at once,
   with its one target not contacted (see the function). */

const unsigned port_qos_game_port = 1002;
const DWORD port_qos_data_room = 0xff * 4;     /* the most cfgQosDataLimitDiv4 can ask for */
static DWORD port_qos_data_limit = 0xff * 4;          /* transport_start_network_libraries's 0xff, times 4 */
const unsigned port_qos_wait = 2000;           /* milliseconds a target has to answer */
const unsigned port_qos_send_time = 800;       /* over which a lookup's probes go out */
const unsigned port_qos_ask_time = 250;        /* from one question for the data alone to the next */
const DWORD port_qos_listen_data = 4;
const DWORD port_qos_listen_rate = 8;
const int port_qos_probe_room = 16;
const int port_qos_reads = 1024;               /* datagrams read in one look */
const int port_qos_target_room = 64;           /* qos_lookup's most */
const int port_qos_lookup_room = 32;           /* the game's handle pool (qos_attempts_initialize 0x7b3e0) */

struct port_listener
{
	bool used;
	XNKID kid;
	DWORD rate;
	DWORD size;
	BYTE data[port_qos_data_room];
};

static port_listener port_listeners[port_key_room];

struct port_lookup
{
	DWORD id;
	XNQOS *qos;
	BYTE *data;                                /* count slots of limit bytes */
	DWORD limit;                               /* the data limit when it was made */
	int count;
	int sends;                                 /* the probes each target is to get */
	int sent;                                  /* and those whose time has come */
	unsigned gap;                              /* milliseconds from one to the next */
	bool data_only;                            /* no probes were asked for, only the data */
	DWORD rate;
	unsigned start;
	unsigned times[port_qos_probe_room];       /* the host's clock when each probe went out */
	XNADDR to[port_qos_target_room];
	XNKID kids[port_qos_target_room];          /* the key each target is asked under */
	bool done[port_qos_target_room];
	BYTE answered[port_qos_target_room][port_qos_probe_room];
	unsigned short trips[port_qos_target_room][port_qos_probe_room];
};

static port_lookup *port_lookups[port_qos_lookup_room];
static DWORD port_last_lookup;                    /* for a host without a random source */
static int port_qos_socket = -1;
static unsigned long port_service_probes;   /* XNetQosServiceLookup's calls, for the trace */

/* a probe: the lookup (4 bytes), the target, the probe, and whether it
   asks for the data; an answer has the first six again, then what it says
   of the data (a port_qos_data_*), the rate (4) and the data's size (2) */
const int port_probe_size = 8;
const int port_reply_size = 14;
const BYTE port_qos_data_none = 0;             /* the machine has none, or was not asked */
const BYTE port_qos_data_here = 1;             /* it follows */
const BYTE port_qos_data_later = 2;            /* not this time (port_qos_data_allowed) */

static port_listener *port_find_listener(const XNKID *kid)
{
	for (int i = 0; i < port_key_room; i++)
		if (port_listeners[i].used && memcmp(&port_listeners[i].kid, kid, sizeof(*kid)) == 0)
			return &port_listeners[i];
	return NULL;
}

/* the QoS socket, opened when first needed; false when it cannot be */
static bool port_qos_open(void)
{
	if (port_qos_socket >= 0)
		return true;
	unsigned base = 0;
	port_net_title(NULL, &base);
	port_net_address any;
	memset(&any, 0, sizeof(any));
	any.family = PORT_NET_FAMILY_IPV4;
	port_port_set(any.port, port_qos_game_port);
	if (!port_add_base(&any, base))
		return false;
	int s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
	if (s < 0)
		return false;
	if (port_net_set_nonblocking(s, 1) == 0 && port_net_set_option(s, PORT_NET_OPTION_BROADCAST, 1) == 0)
	{
		if (port_net_bind(s, &any) == 0)
		{
			port_qos_socket = s;
			return true;
		}
		port_net_report_bind(port_qos_game_port, &any);        /* the next probe or listen tries the port again */
	}
	port_net_close(s);
	return false;
}

/* An answer with the session's data is 18 times as long as the probe that
   asks for it, and a probe's sender can be made up, so somebody could have
   this machine flood another. A machine gets the data at most
   port_qos_data_most times in a row and then once in port_qos_data_time
   milliseconds, and all machines together port_qos_all_most and one in
   port_qos_all_time; an answer past that says "later". */
const unsigned port_qos_data_most = 16;
const unsigned port_qos_data_time = 100;
const unsigned port_qos_all_most = 256;
const unsigned port_qos_all_time = 4;
const int port_qos_asker_room = 32;

struct port_asker
{
	unsigned char address[4];
	unsigned time;                             /* the host's clock when it asked last */
	port_allowance data;
};

static port_asker port_askers[port_qos_asker_room];
static port_allowance port_qos_all;

static bool port_qos_data_allowed(const port_net_address *from)
{
	unsigned now = port_net_milliseconds();
	port_asker *asker = &port_askers[0];
	for (int i = 0; i < port_qos_asker_room; i++)
	{
		if (memcmp(port_askers[i].address, from->address, 4) == 0)
		{
			asker = &port_askers[i];
			break;
		}
		if (now - port_askers[i].time > now - asker->time)
			asker = &port_askers[i];
	}
	if (memcmp(asker->address, from->address, 4) != 0)
	{
		memset(asker, 0, sizeof(*asker));
		memcpy(asker->address, from->address, 4);
	}
	asker->time = now;
	return port_allowed(&asker->data, port_qos_data_most, port_qos_data_time) &&
		port_allowed(&port_qos_all, port_qos_all_most, port_qos_all_time);
}

/* answers a probe when this machine listens under its key */
static void port_qos_answer(const port_net_frame *probe, const BYTE *body, const port_net_address *from)
{
	XNKID kid;
	memcpy(&kid, probe->kid, sizeof(kid));
	port_listener *listener = port_find_listener(&kid);
	if (!listener)
		return;
	static BYTE reply[port_reply_size + port_qos_data_room];
	BYTE data = port_qos_data_none;
	if (body[6] && listener->size > 0)
		data = port_qos_data_allowed(from) ? port_qos_data_here : port_qos_data_later;
	memcpy(reply, body, 6);
	reply[6] = data;
	reply[7] = 0;
	port_put32(reply + 8, listener->rate);
	DWORD size = data == port_qos_data_here ? listener->size : 0;
	reply[12] = (BYTE)size;
	reply[13] = (BYTE)(size >> 8);
	memmove(reply + port_reply_size, listener->data, size);
	port_net_frame frame;
	XNADDR sender;
	memcpy(&sender, probe->sender, sizeof(sender));
	port_frame_start(&frame, PORT_NET_FRAME_QOS_REPLY, &kid, &sender);
	port_net_send_frame(port_qos_socket, &frame, reply, port_reply_size + (int)size, from);
}

static port_lookup *port_find_lookup(DWORD id)
{
	for (int i = 0; i < port_qos_lookup_room; i++)
		if (port_lookups[i] && port_lookups[i]->id == id)
			return port_lookups[i];
	return NULL;
}

/* A lookup's id, which its probes carry and the answers bring back: random,
   so only a machine that was asked can answer. (A count from 1 could be
   guessed by anyone, who could then answer for a session's host.) */
static DWORD port_new_lookup_id(void)
{
	DWORD id;
	do
	{
		if (port_net_random(&id, sizeof(id)))
			id = ++port_last_lookup;
	}
	while (!id || port_find_lookup(id));
	return id;
}

/* a lookup of so many targets, all pending, with room for limit bytes of data
   from each behind its result; NULL when there is no place or no memory */
static port_lookup *port_new_lookup(DWORD count, DWORD limit)
{
	int slot = 0;
	while (slot < port_qos_lookup_room && port_lookups[slot])
		slot++;
	if (slot == port_qos_lookup_room)
		return NULL;
	port_lookup *lookup = (port_lookup *)calloc(1, sizeof(port_lookup));
	XNQOS *qos = (XNQOS *)calloc(1, sizeof(XNQOS) + (count - 1) * sizeof(XNQOSINFO) + count * limit);
	if (!lookup || !qos)
	{
		free(lookup);
		free(qos);
		return NULL;
	}
	lookup->id = port_new_lookup_id();
	lookup->qos = qos;
	lookup->data = (BYTE *)&qos->axnqosinfo[count];
	lookup->limit = limit;
	lookup->count = (int)count;
	lookup->start = port_net_milliseconds();
	qos->cxnqos = qos->cxnqosPending = count;
	port_lookups[slot] = lookup;
	return lookup;
}

/* a target's round trips so far: the shortest and the middle one */
static void port_qos_measure(port_lookup *lookup, int target)
{
	XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
	unsigned short trips[port_qos_probe_room];
	int count = 0;
	for (int probe = 0; probe < lookup->sent; probe++)
		if (lookup->answered[target][probe])
			trips[count++] = lookup->trips[target][probe];
	for (int i = 1; i < count; i++)
		for (int j = i; j > 0 && trips[j - 1] > trips[j]; j--)
		{
			unsigned short swap = trips[j];
			trips[j] = trips[j - 1];
			trips[j - 1] = swap;
		}
	if (count)
	{
		info->wRttMinInMsecs = trips[0];
		info->wRttMedInMsecs = trips[(count - 1) / 2];
	}
}

/* a target is done: one fewer pending */
static void port_qos_finish(port_lookup *lookup, int target)
{
	XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
	info->bFlags = (BYTE)((info->bFlags & ~XNET_XNQOSINFO_PARTIAL_COMPLETE) | XNET_XNQOSINFO_COMPLETE);
	lookup->done[target] = true;
	lookup->qos->cxnqosPending--;
}

/* an answer counts only under the key its target was asked under */
static void port_qos_record(const port_net_frame *frame, const BYTE *body, int size, unsigned now)
{
	port_lookup *lookup = port_find_lookup(port_get32(body));
	int target = body[4], probe = body[5];
	if (!lookup || target >= lookup->count || probe >= lookup->sent || lookup->done[target] ||
		lookup->answered[target][probe] || memcmp(&lookup->kids[target], frame->kid, sizeof(XNKID)) != 0)
		return;
	XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
	unsigned trip = now - lookup->times[probe];
	lookup->answered[target][probe] = 1;
	lookup->trips[target][probe] = (unsigned short)(trip > 0xffff ? 0xffff : trip);
	info->cProbesRecv++;
	info->bFlags |= XNET_XNQOSINFO_TARGET_CONTACTED | XNET_XNQOSINFO_PARTIAL_COMPLETE;
	port_qos_measure(lookup, target);
	DWORD rate = port_get32(body + 8);
	info->dwDnBitsPerSec = rate ? rate : lookup->rate;
	DWORD data_size = body[12] | (body[13] << 8);
	if (body[6] == port_qos_data_here && data_size <= lookup->limit && (int)(port_reply_size + data_size) <= size &&
		!(info->bFlags & XNET_XNQOSINFO_DATA_RECEIVED))
	{
		BYTE *slot = lookup->data + (DWORD)target * lookup->limit;
		memmove(slot, body + port_reply_size, data_size);
		info->pbData = slot;
		info->cbData = (WORD)data_size;
		info->bFlags |= XNET_XNQOSINFO_DATA_RECEIVED;
	}
	if (lookup->data_only && body[6] != port_qos_data_later)
		port_qos_finish(lookup, target);
}

/* sends a lookup's next probe to every target when its time has come. The
   probes keep their distance when a frame took long: two at once would
   measure the same moment. A target the host cannot send the first probe
   to is done at once, so a lookup without a network does not wait; a later
   one that cannot go out is a lost one */
static void port_qos_send(port_lookup *lookup)
{
	unsigned now = port_net_milliseconds();
	if (lookup->sent == lookup->sends || (lookup->sent && now - lookup->times[lookup->sent - 1] < lookup->gap))
		return;
	int probe = lookup->sent++;
	lookup->times[probe] = now;
	for (int target = 0; target < lookup->count; target++)
	{
		if (lookup->done[target])
			continue;
		XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
		BYTE body[port_probe_size];
		port_net_frame frame;
		port_put32(body, lookup->id);
		body[4] = (BYTE)target;
		body[5] = (BYTE)probe;
		body[6] = !(info->bFlags & XNET_XNQOSINFO_DATA_RECEIVED);
		body[7] = 0;
		port_net_address ways[port_way_room];
		int count = port_ways(&lookup->to[target], port_qos_game_port, ways);
		port_frame_start(&frame, PORT_NET_FRAME_QOS_PROBE, &lookup->kids[target], &lookup->to[target]);
		if (port_send_ways(port_qos_socket, &frame, (const char *)body, sizeof(body), ways, count) >= 0)
			info->cProbesXmit++;
		else if (!probe)
			port_qos_finish(lookup, target);
	}
}

/* ---- "a copy is here" ----
   The game says nothing on its own while its session waits for others: it
   answers a search, and a search is a broadcast on the port base of the
   copy that asks. So a session on a second copy of one PC would not be
   found by any other PC, nor one behind a router that hands no broadcast
   on to it. A copy with a session, or with a base that is not the default
   one, therefore sends a hello to everybody every port_hello_time (one
   byte after the header): whoever reads it knows where that copy is, and
   sends its searches there too. A hello is answered once, by one to its
   sender alone, so that both know each other. A copy in the menus or in a
   campaign on the default base sends none. */
const unsigned port_hello_time = 5000;            /* milliseconds */
const BYTE port_hello_asks = 0, port_hello_answers = 1;
static unsigned port_hello_sent;                         /* the host's clock at the last; 0: none yet */
static port_allowance port_hello_answered;

void port_hello(void)
{
	static port_net_address ways[port_everybody_room];
	unsigned now = port_net_milliseconds(), base = 0;
	if (port_net_title(NULL, &base) || (port_hello_sent && now - port_hello_sent < port_hello_time) ||
		!(port_key_in_use() || (port_net_base_chosen() && base != PORT_NET_PORT_BASE_DEFAULT)) || !port_qos_open())
		return;
	port_net_frame frame;
	port_frame_start(&frame, PORT_NET_FRAME_HELLO, NULL, NULL);
	port_send_ways(port_qos_socket, &frame, (const char *)&port_hello_asks, 1, ways, port_everybody(port_qos_game_port, ways));
	port_hello_sent = now ? now : 1;
}

static void port_hello_heard(const port_net_frame *frame, const BYTE *body, int size, const port_net_address *from)
{
	XNADDR sender;
	memcpy(&sender, frame->sender, sizeof(sender));
	if (!port_heard(&sender, from) || size < 1 || body[0] != port_hello_asks ||
		!port_allowed(&port_hello_answered, port_broadcast_most, port_broadcast_time))
		return;
	port_net_frame answer;
	port_frame_start(&answer, PORT_NET_FRAME_HELLO, NULL, &sender);
	port_net_send_frame(port_qos_socket, &answer, &port_hello_answers, 1, from);
}

/* reads every waiting probe and answer, completes the targets whose
   probes are all answered or whose time is up, and sends the probes that
   are due; the calling thread's last socket error is left as it was. At
   most port_qos_reads datagrams in one call, more than any lookup has
   answers (64 targets, 8 probes each), and no more once port_read_time
   milliseconds went by: the rest wait for the next, so a flood of probes
   cannot hold the frame */
void port_probes_run(void)
{
	if (port_qos_socket < 0)
		return;
	int reason = port_net_last_reason(), detail = port_net_last_detail();
	unsigned now = port_net_milliseconds();
	static BYTE body[port_reply_size + port_qos_data_room];
	for (int reads = 0; reads < port_qos_reads; reads++)
	{
		if (reads >= (int)port_read_least && port_net_milliseconds() - now >= port_read_time)
			break;
		port_net_frame frame;
		port_net_address from;
		int read = port_net_receive_frame(port_qos_socket, &frame, body, sizeof(body), &from);
		if (read < 0)
			break;
		if (!port_frame_ours(&frame, &from) || port_frame_for_another(&frame) ||
			port_came_before(port_qos_socket, &frame))
			continue;
		if (frame.kind == PORT_NET_FRAME_HELLO)
			port_hello_heard(&frame, body, read, &from);
		else if (frame.kind == PORT_NET_FRAME_QOS_PROBE && read >= port_probe_size)
			port_qos_answer(&frame, body, &from);
		else if (frame.kind == PORT_NET_FRAME_QOS_REPLY && read >= port_reply_size)
			port_qos_record(&frame, body, read, now);
	}
	for (int i = 0; i < port_qos_lookup_room; i++)
	{
		port_lookup *lookup = port_lookups[i];
		if (!lookup)
			continue;
		for (int target = 0; target < lookup->count; target++)
		{
			if (lookup->done[target])
				continue;
			const XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
			if ((lookup->sent == lookup->sends && info->cProbesRecv >= info->cProbesXmit) || now - lookup->start >= port_qos_wait)
				port_qos_finish(lookup, target);
		}
		port_qos_send(lookup);
	}
	port_net_set_last(reason, detail);
}

void port_probes_start(DWORD data_limit)
{
	port_qos_data_limit = data_limit ? data_limit : port_qos_data_room;
	port_hello_sent = 0;
	port_qos_open();                       /* what other copies say is heard from now on */
}

/* every pending target completes now, uncontacted if unanswered */
void port_probes_end(void)
{
	memset(port_listeners, 0, sizeof(port_listeners));
	for (int i = 0; i < port_qos_lookup_room; i++)
		if (port_lookups[i])
			for (int target = 0; target < port_lookups[i]->count; target++)
				if (!port_lookups[i]->done[target])
					port_qos_finish(port_lookups[i], target);
	if (port_qos_socket >= 0)
		port_net_close(port_qos_socket);
	port_qos_socket = -1;
}

int __stdcall XNetQosListen(const XNKID *kid, const BYTE *data, DWORD size, DWORD bits_per_second, DWORD flags)
{
	if (!kid)
		return 1;
	port_listener *listener = port_find_listener(kid);
	if (flags & XNET_QOS_LISTEN_RELEASE)
	{
		if (!listener)
			return 1;
		memset(listener, 0, sizeof(*listener));
		return 0;
	}
	if ((flags & port_qos_listen_data) && (size > port_qos_data_limit || (size && !data)))
		return 1;
	if (!listener && (flags & XNET_QOS_LISTEN_ENABLE))
	{
		if (!port_qos_open())
			return 1;
		for (int i = 0; i < port_key_room && !listener; i++)
			if (!port_listeners[i].used)
				listener = &port_listeners[i];
		if (!listener)
			return 1;
		listener->used = true;
		listener->kid = *kid;
	}
	if (!listener)
		return 1;
	if (flags & port_qos_listen_data)
	{
		if (size)
			memmove(listener->data, data, size);
		listener->size = size;
	}
	if (flags & port_qos_listen_rate)
		listener->rate = bits_per_second;
	port_probes_run();
	return 0;
}

int __stdcall XNetQosLookup(DWORD count, const XNADDR **addresses, const XNKID **kids, const XNKEY **keys,
	DWORD zero4, DWORD zero5, DWORD zero6, DWORD probes, DWORD bits_per_second, DWORD zero9,
	DWORD zero10, XNQOS **result)
{
	(void)keys; (void)zero4; (void)zero5; (void)zero6; (void)zero9; (void)zero10;
	if (result)
		*result = NULL;
	if (!result || !count || count > (DWORD)port_qos_target_room || !addresses || !kids || !port_qos_open())
		return 1;
	port_lookup *lookup = port_new_lookup(count, port_qos_data_limit);
	if (!lookup)
		return 1;
	lookup->data_only = probes == 0;
	lookup->sends = lookup->data_only ? (int)(port_qos_wait / port_qos_ask_time) :
		probes > (DWORD)port_qos_probe_room ? port_qos_probe_room : (int)probes;
	lookup->gap = lookup->data_only ? port_qos_ask_time : port_qos_send_time / (unsigned)lookup->sends;
	lookup->rate = bits_per_second;
	XNADDR own;
	bool have_own = port_own_address(&own, NULL);
	for (int target = 0; target < lookup->count; target++)
	{
		lookup->qos->axnqosinfo[target].dwUpBitsPerSec = bits_per_second;
		const XNADDR *address = addresses[target];
		bool sendable = address && kids[target] && port_is_machine(address) &&
			port_qos_game_port + port_address_base(address) <= 0xffff;
		if (sendable)
		{
			lookup->kids[target] = *kids[target];
			lookup->to[target] = *address;
			if (have_own && memcmp(address, &own, sizeof(own)) == 0)
			{
				/* this machine itself, over the loopback interface alone */
				DWORD loopback = port_loopback();
				memcpy(&lookup->to[target], &loopback, 4);
				memset((BYTE *)&lookup->to[target] + port_address_others, 0, PORT_NET_OTHERS * 4);
			}
		}
		else
			port_qos_finish(lookup, target);
	}
	*result = lookup->qos;
	port_probes_run();
	return 0;
}

/* The online service's probe. qos_service_lookup 0x7b5e0 is its one
   caller, and online_logon_update_qos_probe 0x2bb04e is that one's: while a Live
   sign-in task's status is 1 (connected) and the game's handle (g_online_logon_qos_probe)
   is NONE, it starts the probe, and it reports the task as still running
   until the probe has no target pending (qos_is_complete 0x7b6c0). The
   port has no online service, so nothing can answer the probe. A failed
   call would leave the handle at NONE, and online_logon_update_qos_probe would start
   the probe again the next frame, every frame: nothing in the game counts
   the tries or limits their time, so the sign-in screen would wait for
   good. So the port answers the way a probe that
   reached no one ends: a result for one target, complete and not
   contacted, nothing pending. The game then counts the probe as done,
   finds no measurement in it (qos_target_result 0x7b7b0 needs the
   contacted flag, so online_logon_finish_qos_probe 0x2bb0e9 passes nothing on and asks
   for no NAT type) and releases it (XNetQosRelease below); the sign-in
   task's own status and users decide the rest (player_slot_on_logon_update
   0x24b869). One call a sign-in. No sign-in in the port reaches status 1
   today (the sign-in task below ends in status 4; offline none starts),
   so the game does not call this yet; online_native_test.cpp checks the
   answer, and a build with a made-up sign-in that reaches status 1 showed
   the game going on with it.
   Without a free result slot the call fails (1), as XNetQosLookup's
   does. */
int __stdcall XNetQosServiceLookup(DWORD zero0, DWORD zero1, XNQOS **result)
{
	(void)zero0; (void)zero1;
	port_net_trace("XNetQosServiceLookup", __builtin_frame_address(0), ++port_service_probes);
	if (!result)
		return 1;
	*result = NULL;
	port_lookup *lookup = port_new_lookup(1, 0);
	if (!lookup)
		return 1;
	port_qos_finish(lookup, 0);            /* no probe goes out, and none is waited for */
	*result = lookup->qos;
	return 0;
}

/* frees a result; 1 for one the port did not hand out */
int __stdcall XNetQosRelease(XNQOS *qos)
{
	for (int i = 0; i < port_qos_lookup_room; i++)
	{
		if (port_lookups[i] && port_lookups[i]->qos == qos)
		{
			free(port_lookups[i]->qos);
			free(port_lookups[i]);
			port_lookups[i] = NULL;
			return 0;
		}
	}
	return 1;
}

#endif
