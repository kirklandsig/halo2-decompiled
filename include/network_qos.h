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

#endif
