/* port: the native networking's quality-of-service probes between machines, and
   the word that a copy is here (docs/how_it_works.md).

   A probe is a small datagram that the machine it goes to answers at once. By
   it the game measures the way to another machine and gets the description of
   that machine's session. The port sends and answers probes itself, over one
   socket of its own. Copies of the port also find each other over that socket,
   by a hello. */

#ifdef PORT_ONLINE_NATIVE

#include "online_native.h"

/* ---- quality-of-service probes ------------------------------------------

   What the game does (network_qos.cpp, and the users named in xtl_net.h):
   - It listens under a session's key. network_session_set_key 0x5fb00 starts
     that (flag 1) and network_session_release_key 0x5fb60 stops it (0x10);
     neither reads the result. session_listing_update_probe_reply 0x731d0 starts
     it too and goes on only on 0. It then gives the data to answer with (5) and
     the rate (9), so 4 marks the data and 8 the rate.
   - It looks up to 64 machines up at once (qos_lookup 0x7b4c0), each by its
     console address and a key. It asks for 8 probes to a channel's machine
     (network_observer_channel_probe 0x77480), and for none where it wants a
     session's data alone (session_state_joining_update_lookup 0x6f4b0).
   - It reads the result itself, with no call: how many targets are pending
     (qos_is_complete 0x7b6c0), then each target's flags, probe counts, round
     trips, rates and data (qos_target_status 0x7b720, qos_target_result
     0x7b7b0). online_search_update 0xb3200 reads a target at its first answer
     and again at the end, so a result is right, as far as it goes, before it is
     complete. session_state_joining_update_lookup waits for the pending count
     to reach 0 with no limit of its own, so every target must complete.
   - It releases the result (qos_release 0x7b650) and forgets it on 0.

   What the port does:
   - One socket, on the game port 1002 plus the base (the game does not use that
     port), sends the probes and answers them, with the port's header. The key in
     the header says whose listener is asked. A machine that listens under that
     key answers with the data and the rate it was given.
   - All of it happens when the game polls the link (transport_update 0x8d7e0
     does so every frame), starts a lookup or sets up a listener.
   - The probes to a target go out over port_qos_send_time. Sent together, they
     would all meet the same moment of the network, and one short gap in it would
     lose them all. Each asks for the session's data until it has come.
   - A lookup of no probes wants the data alone: without it an invitation fails
     and a search drops the session. It asks every port_qos_ask_time until the
     machine has given the data, or said that it has none.
   - A target is complete when every probe sent is answered, the data alone
     is settled, the first send fails or port_qos_wait passes.
   - A round trip is from the probe's sending to the frame its answer is read
     in, so it includes up to a frame at each end. For member latency,
     network_session_get_member_latency 0x64480 takes the median as 50 ms at
     least and 2,000 at most.
   - No bandwidth is measured. A result gives the lookup's own rate upstream and
     the target's rate downstream, or the lookup's own if the target gives 0. */

const unsigned port_qos_game_port = 1002;
const DWORD port_qos_data_room = 0xff * 4;     /* the most that cfgQosDataLimitDiv4, a byte, can ask for */
static DWORD port_qos_data_limit = port_qos_data_room;     /* what the game asked for (port_probes_start) */
const unsigned port_qos_wait = 2000;           /* milliseconds a target has to answer */
const unsigned port_qos_send_time = 800;       /* over which a lookup's probes go out */
const unsigned port_qos_ask_time = 250;        /* from one question for the data alone to the next */
const DWORD port_qos_listen_data = 4;          /* XNetQosListen's flags for the data and the rate */
const DWORD port_qos_listen_rate = 8;
const int port_qos_probe_room = 16;            /* the most probes to a target */
const int port_qos_reads = 1024;               /* datagrams read in one look */
const int port_qos_target_room = 64;           /* qos_lookup's most */
const int port_qos_lookup_room = 32;           /* the game's handle pool (qos_attempts_initialize 0x7b3e0) */

/* a key that is listened under, and what its probes are answered with */
struct port_listener
{
	bool used;
	XNKID kid;
	DWORD rate;
	DWORD size;
	BYTE data[port_qos_data_room];
};

static port_listener port_listeners[port_key_room];

/* a lookup, from its start until its result is released */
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
	unsigned start;                            /* the host's clock when it began */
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
	port_write_be16(any.port, port_qos_game_port);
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

/* An answer with the session's data can be over 16 times as long as the probe
   that asks for it, and a probe's sender can be made up, so somebody could
   have this machine flood another. A machine gets the data at most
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
	port_write_le32(reply + 8, listener->rate);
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

/* A lookup's id, which its probes carry and the answers bring back: random
   to make it hard to guess, or a count from 1 when the host has no random
   source. */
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
	port_lookup *lookup = port_find_lookup(port_read_le32(body));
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
	DWORD rate = port_read_le32(body + 8);
	info->dwDnBitsPerSec = rate ? rate : lookup->rate;
	DWORD data_size = port_read_le16(body + 12);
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

/* sends a lookup's next probe to every target when its time has come: one at
   a time even after a long frame, since two at once would measure the same
   moment. A target to which the host cannot send the first probe is done at
   once, so a lookup without a network does not wait. A later probe that cannot
   go out counts as lost */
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
		port_write_le32(body, lookup->id);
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
   answers a search, and a search normally goes out on the port base of the
   copy that asks. So a search can miss a session on a second copy of one PC
   or one behind a router that hands no broadcast on to it. A copy with a
   session, or one that chose a different base because the usual ports were
   taken, therefore sends a hello to everybody every port_hello_time (one
   byte after the header): whoever reads it knows where that copy is, and
   sends its searches there too. A new neighbor's hello gets an answer to
   its sender alone, so that both know each other. A copy without a session
   on the default base sends only answers. */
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

/* Reads the probes and answers that wait, completes the targets whose probes
   are all answered or whose time is up, and sends the probes that are due. The
   calling thread's last socket error is left as it was.
   A flood of probes must not hold the frame up, so one call reads at most
   port_qos_reads datagrams (more than a lookup of the game's has answers: 64
   targets, 8 probes each) and checks the port_read_time limit in milliseconds
   after port_read_least reads. The rest wait for the next call. */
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

/* Starts or stops listening under a key, and sets the data and the rate that its
   probes are answered with, as the flags say. 0 on success, 1 on failure. A
   key is listened under even while another program has the probe port, since
   network_session_set_key does not ask again. Its probes are answered once the
   port is this copy's */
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
	port_qos_open();
	port_probes_run();
	return 0;
}

/* Starts a lookup of so many machines and sends its first probes: 0 with a result
   that fills in as the answers come, or 1 with none. No probes: the data alone.
   Only the key identifiers are used, not the keys. */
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
		}
		else
			port_qos_finish(lookup, target);
	}
	*result = lookup->qos;
	port_probes_run();
	return 0;
}

/* The online service's probe, which reaches no one: its result is complete at
   once, with one target that was not contacted.

   It must not fail. While a sign-in is connected and has no probe,
   online_logon_update_qos_probe 0x2bb04e starts one (qos_service_lookup 0x7b5e0)
   and waits for it. After a failure it would start another every frame with no
   end, and the sign-in screen would wait for good. With this result the game
   counts the probe as done, takes no measurement from it (qos_target_result
   0x7b7b0 needs the contacted flag) and releases it
   (online_logon_finish_qos_probe 0x2bb0e9). Without a measurement,
   online_logon_finish_qos_probe skips the NAT type lookup.

   No sign-in of the port's gets connected (online_accounts.cpp), so the game does
   not come here; online_native_test.cpp checks the answer. Without a free place
   for a result the call fails, as XNetQosLookup does. */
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
