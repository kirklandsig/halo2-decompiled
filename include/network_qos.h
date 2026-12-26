/* A quality of service probe reports round-trip times in milliseconds and bandwidth in
   bits per second for one target. The reply can also carry the host's session description. */

#ifndef NETWORK_QOS_H
#define NETWORK_QOS_H

#include "base_definitions.h"
#include <xtl.h>

/* How a lookup probes: with eight probes for each target, or with as many as the console chooses. */
enum e_qos_lookup_kind
{
	_qos_lookup_eight_probes,
	_qos_lookup_default_probes,

	k_qos_lookup_kind_count
};

enum e_qos_target_status
{
	_qos_target_waiting,            /* before the first probe */
	_qos_target_probing,
	_qos_target_partial,            /* has some results */
	_qos_target_no_contact,         /* also for a handle that is no longer valid */
	_qos_target_disabled,
	_qos_target_answered
};

struct s_qos_result
{
	long probes_sent;
	long probes_received;
	long rtt_minimum;
	long rtt_median;
	long upstream_bits_per_second;
	long downstream_bits_per_second;
	long data_size;
	/* The reply data stays valid until the caller releases the probe. */
	byte *data;
};

bool qos_target_result(long handle, long index, s_qos_result *result);

/* A machine to probe: the session it is in, that session's key and the machine's address. */
struct s_qos_target
{
	XNKID session_id;
	XNKEY key;
	XNADDR address;
};

enum { k_qos_maximum_targets = 64 };    /* of one lookup */

/* what the probe of a session's host may use of the connection */
enum { k_session_probe_bits_per_second = 0x10000 };

/* A lookup in the pool of the transport (g_transport_and_bandwidth_globals.qos_attempts). A handle has its
   index in the low 16 bits and its salt in the high ones. */
struct s_qos_handle
{
	short salt;
	short state;                    /* always 1. Nothing reads it. */
	XNQOS *qos;
};

/* Probes up to k_qos_maximum_targets machines and returns NONE on failure. A bandwidth of NONE selects the default of the kind.
   Results follow the order of the targets. */
long __fastcall qos_lookup(long kind, long count, long bits_per_second, s_qos_target *targets);

/* The service probe uses the same handle pool as machine lookups and returns NONE on failure. */
long __fastcall qos_service_lookup(void);

/* The slot returns to the pool even if the transport fails to release the probe. */
void __fastcall qos_release(long handle);

/* The lookup finishes when no targets are pending. A missing or stale handle also counts as complete. */
bool __fastcall qos_is_complete(long handle);

/* Returns an e_qos_target_status. */
long __fastcall qos_target_status(long handle, long index);

#endif
