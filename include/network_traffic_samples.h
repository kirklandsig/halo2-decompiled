/* The packet link counts payload and wire traffic separately in each direction.
   The observer uses the same counters to measure traffic on its connections. */

#ifndef NETWORK_TRAFFIC_SAMPLES_H
#define NETWORK_TRAFFIC_SAMPLES_H

#include "base_definitions.h"
#include "layout_checks.h"

#define NUMBER_OF_STATISTICS_SAMPLES 20

struct s_network_traffic
{
	long packets;
	long bytes;
};

static inline void network_traffic_clear(s_network_traffic *traffic)
{
	traffic->packets = 0;
	traffic->bytes = 0;
}

/* The first two counters cover all traffic since the last reset. The total covers the last
   20 completed periods. The interval is in milliseconds. The rate_scale factor converts
   the total to a rate per second. */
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
	dword period_start;
	s_network_traffic current;
	long interval;
	long period;
	real rate_scale;
	long sample_index;
	s_network_traffic samples[NUMBER_OF_STATISTICS_SAMPLES];
	s_network_traffic total;
	long unknownd4;
};

/* A window over the last packets: how many of them were lost, or late. The total counts the ones among them,
   and elapsed is the time from the oldest to the newest in milliseconds. */
struct s_network_samples
{
	long count;                     /* how many packets the window holds */
	long index;
	struct
	{
		dword time;
		long value;
	} entries[32];
	long total;
	long elapsed;
};
CHECK_SIZE(s_network_samples, 0x110);

void network_statistics_initialize(s_network_statistics *statistics, long interval);
void network_statistics_update(s_network_statistics *statistics);

/* A packet that arrives on a period boundary counts toward the new period. */
static inline void network_statistics_add(s_network_statistics *statistics, long size)
{
	network_statistics_update(statistics);
	statistics->packets++;
	statistics->bytes += size;
	statistics->current.packets++;
	statistics->current.bytes += size;
}

#endif
