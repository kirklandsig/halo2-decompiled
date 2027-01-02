/* One socket handles quality-of-service (QoS) probes, discovery, connection
   requests and close notices (docs/how_it_works.md).

   Start at XNetQosLookup to see how the game measures a round trip and
   asks for a session description. XNetQosListen sets up the reply.
   port_hello announces this copy to others on the network.

   port_probe_connection sends a QoS probe without asking for session data.
   port_send_close tells the peer the channel has closed. port_probes_run
   passes connection replies and close notices to port_connection_message
   in online_machines.cpp. */

#ifdef PORT_ONLINE_NATIVE

#include "online_native.h"

/* ---- quality-of-service probes ----

   The game looks a machine up by its address and a session's key, and reads the result
   itself while it grows. The port sends the probes and answers them over one socket, on the
   game port 1002 plus the base, whenever the game polls the link, starts a lookup or
   sets up a listener. docs/how_it_works.md, "The
   probes, call by call", has what the game's callers rely on and what the port does. */

const unsigned port_qos_game_port = PORT_NET_PROBE_PORT;
const DWORD port_qos_data_room = 0xff * 4;     /* the most that cfgQosDataLimitDiv4, a byte, can ask for */
static DWORD port_qos_data_limit = port_qos_data_room;     /* what the game asked for (port_probes_start) */
const unsigned port_qos_wait = 2000;           /* milliseconds a target has to answer */
const unsigned port_qos_send_time = 800;       /* divide by the scheduled probe rounds for the minimum gap in ms */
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
	int scheduled_rounds;                      /* one attempt per unfinished target in each round */
	int rounds_started;                        /* includes rounds in which every send failed */
	unsigned gap;                              /* milliseconds from one to the next */
	bool data_only;                            /* no probes were asked for, only the data */
	DWORD rate;
	unsigned start;                            /* the host's clock when it began */
	unsigned times[port_qos_probe_room];       /* the host's clock at the start of each round */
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

/* A probe and its reply share bytes 0 through 5 of their bodies.
   All offsets start after the 60-byte header. Bytes 0 through 3 hold
   the lookup ID, byte 4 the target index and byte 5 the probe index.
   In a probe, byte 6 asks for the session data when nonzero.
   In a reply, byte 6 gives the data status (port_qos_data_*).
   Both send zero in byte 7. A reply adds the rate in bytes 8 through 11
   and the data size in bytes 12 and 13, followed by the data.
   Numbers that span several bytes have the low byte first. */
const int port_qos_target_index = 4;
const int port_qos_probe_index = 5;
const int port_qos_echo_bytes = 6;
const int port_qos_data_flag = port_qos_echo_bytes;
const int port_qos_reserved = 7;
const int port_probe_size = 8;
const int port_qos_rate_offset = 8;
const int port_qos_length_offset = 12;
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
		port_net_report_bind(port_qos_game_port, &any);        /* the next hello, listen or lookup tries the port again */
	}
	port_net_close(s);
	return false;
}

/* The port limits replies that carry session data. Such a reply can be
   over 16 times as long as the probe. Someone can fake the sender's
   address and make this machine flood another.
   Each remembered IPv4 address gets up to port_qos_data_most replies
   in a row and earns one more every port_qos_data_time milliseconds.
   The table holds port_qos_asker_room addresses. A new address takes
   the place of the least recent one and starts with a full allowance.
   All addresses together get up to port_qos_all_most replies in a row
   and earn one more every port_qos_all_time milliseconds.
   A reply past either limit says "later". */
const unsigned port_qos_data_most = 16;
const unsigned port_qos_data_time = 100;
const unsigned port_qos_all_most = 256;
const unsigned port_qos_all_time = 4;
const int port_qos_asker_room = 32;

struct port_asker
{
	unsigned char address[4];
	unsigned time;                             /* the host's clock when it asked last */
	port_allowance data_allowance;
};

static port_asker port_askers[port_qos_asker_room];
static port_allowance port_qos_all_allowance;

/* Returns true if both limits allow a reply with data. Charge the
   sender first, even when the shared allowance has run out. */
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
	return port_allowed(&asker->data_allowance, port_qos_data_most, port_qos_data_time) &&
		port_allowed(&port_qos_all_allowance, port_qos_all_most, port_qos_all_time);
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
	if (body[port_qos_data_flag] && listener->size > 0)
		data = port_qos_data_allowed(from) ? port_qos_data_here : port_qos_data_later;
	memcpy(reply, body, port_qos_echo_bytes);
	reply[port_qos_data_flag] = data;
	reply[port_qos_reserved] = 0;
	port_write_le32(reply + port_qos_rate_offset, listener->rate);
	DWORD size = data == port_qos_data_here ? listener->size : 0;
	port_write_le16(reply + port_qos_length_offset, size);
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

/* A connection request is an ordinary probe without session data.
   Its target index is outside the game's lookup table. Older copies
   echo it unchanged. Keep the same ID across retries so that a slow
   reply can still arrive after the next probe. */
const BYTE port_connection_target = 0xff;

static void port_send_control(const XNADDR *address, const XNKID *kid, int kind, const BYTE *body, int size)
{
	int reason = port_net_last_reason(), detail = port_net_last_detail();
	if (port_qos_open())
	{
		port_net_address ways[port_way_room];
		int count = port_ways(address, port_qos_game_port, ways);
		port_net_frame frame;
		port_frame_start(&frame, kind, kid, address);
		port_send_ways(port_qos_socket, &frame, (const char *)body, size, ways, count);
	}
	port_net_set_last(reason, detail);
}

void port_probe_connection(port_association *entry)
{
	entry->probe_time = port_net_milliseconds();
	if (!entry->probe_id)
		entry->probe_id = port_new_lookup_id();
	BYTE body[port_probe_size] = { 0 };
	port_write_le32(body, entry->probe_id);
	body[port_qos_target_index] = port_connection_target;
	port_send_control(&entry->address, &entry->kid, PORT_NET_FRAME_QOS_PROBE, body, sizeof(body));
}

void port_send_close(const XNADDR *address, const XNKID *kid)
{
	const BYTE closed = 0;
	port_send_control(address, kid, PORT_NET_FRAME_CLOSE, &closed, 1);
}

/* Allocate, register and return a lookup with all targets pending.
   Reserve limit bytes per target after the array of results.
   Return NULL if no slot or memory is available. */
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
	for (int probe = 0; probe < lookup->rounds_started; probe++)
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

/* Records a probe's first accepted answer in the target's result.
   The key identifier must match the one used to ask that target.
   Each answer updates the round trips and download rate. The first
   session data that fits stays in the result. For a data-only request,
   any accepted answer except "later" completes the target. */
static void port_qos_record(const port_net_frame *frame, const BYTE *body, int size, unsigned now)
{
	port_lookup *lookup = port_find_lookup(port_read_le32(body));
	int target = body[port_qos_target_index], probe = body[port_qos_probe_index];
	if (!lookup || now - lookup->start >= port_qos_wait || target >= lookup->count ||
		probe >= lookup->rounds_started || lookup->done[target] ||
		lookup->answered[target][probe] || memcmp(&lookup->kids[target], frame->kid, sizeof(XNKID)) != 0)
		return;
	XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
	unsigned trip = now - lookup->times[probe];
	lookup->answered[target][probe] = 1;
	lookup->trips[target][probe] = (unsigned short)(trip > 0xffff ? 0xffff : trip);
	info->cProbesRecv++;
	info->bFlags |= XNET_XNQOSINFO_TARGET_CONTACTED | XNET_XNQOSINFO_PARTIAL_COMPLETE;
	port_qos_measure(lookup, target);
	DWORD rate = port_read_le32(body + port_qos_rate_offset);
	info->dwDnBitsPerSec = rate ? rate : lookup->rate;
	DWORD data_size = port_read_le16(body + port_qos_length_offset);
	if (body[port_qos_data_flag] == port_qos_data_here && data_size <= lookup->limit &&
		(int)(port_reply_size + data_size) <= size && !(info->bFlags & XNET_XNQOSINFO_DATA_RECEIVED))
	{
		BYTE *slot = lookup->data + (DWORD)target * lookup->limit;
		memmove(slot, body + port_reply_size, data_size);
		info->pbData = slot;
		info->cbData = (WORD)data_size;
		info->bFlags |= XNET_XNQOSINFO_DATA_RECEIVED;
	}
	if (lookup->data_only && body[port_qos_data_flag] != port_qos_data_later)
		port_qos_finish(lookup, target);
}

/* Sends the next probe to each unfinished target when it is due.
   Even after a long frame, only one probe per target goes out at a time.
   Two at once would measure the same moment.
   If the first send fails, the target completes at once so a lookup
   without a network does not wait. A later failed send uses up one
   scheduled attempt. Only successful sends count toward the number
   of answers the port waits for. */
static void port_qos_send(port_lookup *lookup)
{
	unsigned now = port_net_milliseconds();
	if (lookup->rounds_started == lookup->scheduled_rounds ||
		(lookup->rounds_started && now - lookup->times[lookup->rounds_started - 1] < lookup->gap))
		return;
	int probe = lookup->rounds_started++;
	lookup->times[probe] = now;
	for (int target = 0; target < lookup->count; target++)
	{
		if (lookup->done[target])
			continue;
		XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
		BYTE body[port_probe_size];
		port_net_frame frame;
		port_write_le32(body, lookup->id);
		body[port_qos_target_index] = (BYTE)target;
		body[port_qos_probe_index] = (BYTE)probe;
		body[port_qos_data_flag] = !(info->bFlags & XNET_XNQOSINFO_DATA_RECEIVED);
		body[port_qos_reserved] = 0;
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
   taken, therefore sends a periodic hello to everybody (one byte after
   the header). Whoever reads it knows where that copy is, and
   sends its searches there too. The port answers a new neighbor's hello
   request only if the rate limit allows it. The answer goes to its sender
   alone, so that both know each other. A copy without a session on the
   default base sends one hello as its network starts and then only answers.
   The one tells the others at once that its last run fell over (port_note_run). */
const unsigned port_hello_time = 5000;            /* milliseconds */
/* A browser that just started cannot reach a second copy until its
   hello arrives. Leave time for the next search (every 1.5 seconds). */
const unsigned port_second_copy_time = 3000;
const BYTE port_hello_asks = 0, port_hello_answers = 1;
static unsigned port_hello_sent;                         /* the host's clock at the last; 0: none yet */
static port_allowance port_hello_answer_allowance;

void port_hello(void)
{
	static port_net_address ways[port_everybody_room];
	unsigned now = port_net_milliseconds(), base = 0;
	if (port_net_title(NULL, &base))
		return;
	bool second = port_net_base_chosen() && base != PORT_NET_PORT_BASE_DEFAULT;
	if (port_hello_sent && ((!second && !port_key_in_use()) ||
		now - port_hello_sent < (second ? port_second_copy_time : port_hello_time)))
		return;
	if (!port_qos_open())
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
		!port_allowed(&port_hello_answer_allowance, port_broadcast_most, port_broadcast_time))
		return;
	port_net_frame answer;
	port_frame_start(&answer, PORT_NET_FRAME_HELLO, NULL, &sender);
	port_net_send_frame(port_qos_socket, &answer, &port_hello_answers, 1, from);
}

/* Handle hellos, probes, QoS and connection replies, and close notices.
   Finish targets that have all their answers or have timed out, then send
   due probes. Preserve the calling thread's last socket error.

   To keep a flood from delaying the frame, make at most port_qos_reads
   receive calls and check the time limit after port_read_least reads.
   With simulated lag, one call can queue several datagrams. */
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
		else if (frame.kind == PORT_NET_FRAME_CLOSE && read == 1 && body[0] == 0)
			port_connection_message(&frame, &from, 0);
		else if (frame.kind == PORT_NET_FRAME_QOS_REPLY && read >= port_reply_size)
		{
			if (body[port_qos_target_index] == port_connection_target && !body[port_qos_probe_index])
				port_connection_message(&frame, &from, port_read_le32(body));
			else
				port_qos_record(&frame, body, read, port_net_milliseconds());
		}
	}
	for (int i = 0; i < port_qos_lookup_room; i++)
	{
		port_lookup *lookup = port_lookups[i];
		if (!lookup)
			continue;
		now = port_net_milliseconds();
		for (int target = 0; target < lookup->count; target++)
		{
			if (lookup->done[target])
				continue;
			const XNQOSINFO *info = &lookup->qos->axnqosinfo[target];
			if ((lookup->rounds_started == lookup->scheduled_rounds && info->cProbesRecv >= info->cProbesXmit) ||
				now - lookup->start >= port_qos_wait)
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
	port_qos_open();                       /* start receiving from other copies if the socket opens */
}

/* Stops every listener, completes every pending target and closes the QoS
   socket. A target without an answer completes as not contacted. The results
   stay valid until the game releases them with XNetQosRelease. */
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

/* Starts a lookup of count machines and sends the first probes. Returns
   0 with a result that fills in as answers arrive, or 1 with no result.
   A probe count of zero asks for session data alone. The port repeats
   the request until it gets an answer other than "later", runs out of
   attempts or reaches the time limit. A failed first send ends the
   request for that machine at once.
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
	lookup->scheduled_rounds = lookup->data_only ? (int)(port_qos_wait / port_qos_ask_time) :
		probes > (DWORD)port_qos_probe_room ? port_qos_probe_room : (int)probes;
	lookup->gap = lookup->data_only ? port_qos_ask_time : port_qos_send_time / (unsigned)lookup->scheduled_rounds;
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

/* Returns 0 with a completed probe that contacts no one. Its result has
   one target. Returns 1 if the caller supplies no result pointer or the
   port cannot allocate a result, as XNetQosLookup does.

   An unreachable service must count as a completed probe. While a sign-in
   is connected and has no probe, online_logon_update_qos_probe 0x2bb04e
   starts one through qos_service_lookup 0x7b5e0 and waits for it.
   If the call reports failure, the game tries again every frame while
   the sign-in stays connected. The screen waits forever if every retry
   fails and the sign-in stays connected.

   The game takes no measurement because qos_target_result 0x7b7b0
   requires the contacted flag. online_logon_finish_qos_probe 0x2bb0e9
   releases the result and skips the NAT type lookup without a measurement.

   No sign-in connects in online_accounts.cpp, so the game does not
   reach this call. online_native_test.cpp checks the answer. */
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
