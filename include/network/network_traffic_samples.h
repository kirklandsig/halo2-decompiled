/* The packet link counts payload and wire traffic separately in each direction.
   The observer uses the same counters to measure traffic on its connections. It also remembers the outcome of
   each connection's last packets (s_network_samples) to notice loss and congestion. */

#ifndef NETWORK_TRAFFIC_SAMPLES_H
#define NETWORK_TRAFFIC_SAMPLES_H

#include "base_definitions.h"
#include "layout_checks.h"

#define NUMBER_OF_STATISTICS_SAMPLES 20

enum { k_network_sample_capacity = 32 };

/* The link and observer count packets and bytes together for each traffic period. */
struct s_network_traffic
{
	long packets;
	long bytes;
};

/* Counts the traffic in one direction, both since the last reset and over a sliding window.
   The window spans 20 periods of interval / 20 whole milliseconds each. The first two counters
   cover all traffic since the last reset. The total covers the last 20 completed periods.
   The rate_scale factor converts the total to a rate per second. */
struct s_network_statistics
{
	s_network_statistics()
	{
		interval = 0;
		period = 0;
		rate_scale = 0.0f;
	}

	unsigned __int64 packets;
	unsigned __int64 bytes;
	dword period_start;  /* network time in milliseconds, zero until the first update */
	s_network_traffic current;
	long interval;
	long period;  /* milliseconds in one sample */
	real rate_scale;
	long sample_index;  /* next sample to replace */
	s_network_traffic samples[NUMBER_OF_STATISTICS_SAMPLES];
	s_network_traffic total;
	long unknownd4;
};

/* The observer keeps two windows. A loss counts in both, a late delivery only in the congestion window. */
struct s_network_samples
{
	long count;  /* configured window length in packets, from 1 through k_network_sample_capacity */
	long index;  /* next entry to replace */
	struct
	{
		dword time;  /* network time in milliseconds */
		long value;  /* one if the packet counts toward this total, zero otherwise */
	} entries[k_network_sample_capacity];
	long total;
	long elapsed;  /* milliseconds since the entry just replaced */
};
CHECK_SIZE(s_network_samples, 0x110);

static inline void network_traffic_clear(s_network_traffic *traffic)
{
	traffic->packets = 0;
	traffic->bytes = 0;
}

/* Set the sampling period from interval in milliseconds and reset the counters.
   The caller must supply at least NUMBER_OF_STATISTICS_SAMPLES milliseconds.
   Dividing interval by the sample count discards any fraction of a millisecond. */
void network_statistics_initialize(s_network_statistics *statistics, long interval);

/* Roll completed periods into the total. After more than NUMBER_OF_STATISTICS_SAMPLES whole periods,
   discard the completed samples but keep the current sample and the counts since reset. */
void network_statistics_update(s_network_statistics *statistics);

/* Add one packet and its size in bytes to the current period and the counts since reset.
   A packet counted on a period boundary belongs to the new period. */
static inline void network_statistics_add(s_network_statistics *statistics, long size)
{
	network_statistics_update(statistics);
	statistics->packets++;
	statistics->bytes += size;
	statistics->current.packets++;
	statistics->current.bytes += size;
}

#endif
