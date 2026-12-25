/* A quality of service probe reports round-trip times in milliseconds and bandwidth in
   bits per second for one target. The reply can also carry the host's session description. */

#ifndef NETWORK_QOS_H
#define NETWORK_QOS_H

#include "base_definitions.h"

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

struct s_qos_target;

/* The lookup probes up to 64 machines and returns NONE on failure. A bandwidth of NONE selects the default
   for kind 0 or 1. Results follow the order of the targets. */
long __fastcall qos_lookup(long kind, long count, long bits_per_second, s_qos_target *targets);

/* The service probe uses the same handle pool as machine lookups and returns NONE on failure. */
long __fastcall qos_service_lookup(void);

/* The slot returns to the pool even if the transport fails to release the probe. */
void __fastcall qos_release(long handle);

/* The lookup finishes when no targets are pending. A missing or stale handle also counts as complete. */
bool __fastcall qos_is_complete(long handle);

/* A target reports 0 before the first probe, 1 while probing and 2 for partial results. When that target
   finishes, it reports 4 if disabled, 5 for a reply or 3 for no contact. A missing or stale handle also
   returns 3. */
long __fastcall qos_target_status(long handle, long index);

#endif
