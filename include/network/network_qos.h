/* The game probes other machines and the online service to measure connection quality (quality of service, or
   QoS). A host can send its session description along with the reply. */

#ifndef NETWORK_QOS_H
#define NETWORK_QOS_H

#include "base_definitions.h"
#include <xtl.h>

enum
{
	k_qos_maximum_targets = 64,             /* per lookup */
	k_session_probe_bits_per_second = 0x10000
};

/* The lookup kind selects the probe count and the rate used when bits_per_second is NONE. */
enum e_qos_lookup_kind
{
	_qos_lookup_eight_probes,      /* Eight per target, 16,384 bits per second by default. */
	_qos_lookup_default_probes,    /* Zero probes for data alone, 4,096 bits per second by default. */

	k_qos_lookup_kind_count
};

enum e_qos_target_status
{
	_qos_target_waiting,            /* before the first probe */
	_qos_target_probing,
	_qos_target_partial,            /* Check qos_target_result for usable measurements. */
	_qos_target_no_contact,         /* also for a handle that is no longer valid */
	_qos_target_disabled,           /* Probing is complete. The network library reports the target as disabled. */
	_qos_target_answered
};

/* The caller supplies one session ID, key and machine address per target. */
struct s_qos_target
{
	XNKID session_id;
	XNKEY key;
	XNADDR address;
};

/* One lookup with all its targets, in a slot of the transport's qos_attempts pool. Callers hold a handle, which is
   a number with the slot's index in the low 16 bits and its salt in the high 16 bits. A different salt rejects
   an old handle. The salt can repeat when the counter wraps or the pool restarts. */
struct s_qos_lookup
{
	short salt;
	short state;                    /* Set to 1 at allocation. Nothing reads it. */
	XNQOS *qos;                     /* the console's own record of the probes and their replies */
};

/* The caller keeps the measurements for one target. Only the reply data belongs to the lookup. */
struct s_qos_result
{
	long probes_sent;
	long probes_received;
	long rtt_minimum;               /* Shortest round trip in milliseconds. */
	long rtt_median;                /* Median round trip in milliseconds. */
	long upstream_bits_per_second;
	long downstream_bits_per_second;
	long data_size;                 /* Bytes of reply data, zero if absent. */
	byte *data;                     /* NULL if absent. Read before qos_release. */
};

/* Copy measurements and return true only if the target answered and the results are partial or complete.
   Otherwise return false and leave result alone. Supply a target index from zero through the number of targets
   probed minus one. Neither this function nor qos_target_status checks it. */
bool qos_target_result(long handle, long target_index, s_qos_result *result);

/* Probe up to k_qos_maximum_targets machines. Ignore extra targets. Return a handle or NONE on failure.
   Pass NONE for bits_per_second to use the default for the chosen e_qos_lookup_kind. */
long __fastcall qos_lookup(long kind, long target_count, long bits_per_second, s_qos_target *targets);

/* Probe the online service. Returns a handle for a single target or NONE on failure. */
long __fastcall qos_service_lookup(void);

/* End the lookup and give its slot back to the pool even if the transport fails to release
   the probe. Ignore missing or stale handles. */
void __fastcall qos_release(long handle);

/* True when no targets are pending or the handle is missing or stale. */
bool __fastcall qos_is_complete(long handle);

/* Return an e_qos_target_status. Use the same zero-based target index as qos_target_result. */
long __fastcall qos_target_status(long handle, long target_index);

#endif
