// @flags /O2 /arch:SSE /Gr
/* The game estimates how many players this machine can host from connection probes and
   traffic measured while hosting. Saved preferences hold the last eight samples of each kind.
   The observer uses the estimate to set its traffic budget and voice limits. */

#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include "globals.h"
#include "session_channel_observer.h"
#include "network_configuration_records.h"
#include "saved_preferences.h"
#include "real_math_types.h"
#include <xtl.h>
#include <string.h>

struct s_network_observer;
void network_observer_reset_bandwidth(s_network_observer *observer);

/* Bandwidth estimates, session latency and connection quality use the same trimmed mean.
   The configured fraction comes off each end of the sorted samples. Callers must supply
   at most 128 samples and leave at least one after trimming. */
// @retail 0x7f190
long samples_trimmed_mean(const long *samples, long count)
{
	long sorted[128];
	long trim = real_truncate(count * *g_transport_and_bandwidth_globals.estimate_configuration);
	long used;
	long total;
	long i;

	if (trim > 0)
	{
		for (used = 0; used < count; used++)
		{
			for (long j = used; j >= 0; j--)
			{
				if (j <= 0 || sorted[j - 1] <= samples[used])
				{
					sorted[j] = samples[used];
					break;
				}
				sorted[j] = sorted[j - 1];
			}
		}
		used -= trim * 2;
		memmove(sorted, &sorted[trim], used * sizeof(long));
	}
	else
	{
		memcpy(sorted, samples, count * sizeof(long));
		used = count;
	}
	total = 0;
	for (i = 0; i < used; i++)
		total += sorted[i];
	return total / used;
}

// The trim fraction is the first field of the estimate settings. Online logon enables estimation.
// @retail 0x7f020
bool bandwidth_estimate_initialize(s_network_observer *observer, real *trim)
{
	g_transport_and_bandwidth_globals.observer = observer;
	g_transport_and_bandwidth_globals.is_estimation_enabled = false;
	g_transport_and_bandwidth_globals.has_measured_rate = false;
	g_transport_and_bandwidth_globals.has_loaded_samples = false;
	g_transport_and_bandwidth_globals.estimate_configuration = trim;
	g_transport_and_bandwidth_globals.estimated_bandwidth = NONE;
	g_transport_and_bandwidth_globals.player_limit = 16;
	memset(g_transport_and_bandwidth_globals.bandwidth_samples, 0, sizeof(g_transport_and_bandwidth_globals.bandwidth_samples));
	g_transport_and_bandwidth_globals.is_estimator_initialized = true;
	return true;
}

// Each measurement starts with fresh observer counters and a network timestamp in milliseconds.
// @retail 0x7f260
void bandwidth_estimate_begin_measurement(void)
{
	if (g_transport_and_bandwidth_globals.is_estimator_initialized)
	{
		network_observer_reset_bandwidth(g_transport_and_bandwidth_globals.observer);
		g_transport_and_bandwidth_globals.is_measuring = true;
		if (g_network_time_is_fixed)
			g_transport_and_bandwidth_globals.measurement_start_time = g_network_time_fixed_value;
		else
			g_transport_and_bandwidth_globals.measurement_start_time = GetTickCount();
	}
}

void network_observer_set_voice_capacities(s_network_observer *observer);

struct s_estimate_configuration
{
	real trim;
	long minimum_samples;
	long reserve;
	long minimum;
	long minimum_measurement_time;
	long maximum_over_threshold_fraction;
	long threshold;
	long probe_growth_margin;
	long step;
};


void bandwidth_estimate_recalculate(void);

struct s_bandwidth_sample
{
	byte unknown00[0x10];
	long value;
};

// Slots 1 through 8 hold probe upload rates, with their count in slot 0.
// Slot 26 counts probes that beat the measured estimate by more than the configured margin.
// @retail 0x7f0d0
void __stdcall bandwidth_estimate_add_probe_result(const byte *data)
{
	const s_bandwidth_sample *sample = (const s_bandwidth_sample *)data;
	if (!g_transport_and_bandwidth_globals.has_loaded_samples)
	{
		memcpy(g_transport_and_bandwidth_globals.bandwidth_samples, global_preferences_globals.current.bandwidth_samples, sizeof(g_transport_and_bandwidth_globals.bandwidth_samples));
		g_transport_and_bandwidth_globals.has_loaded_samples = true;
		bandwidth_estimate_recalculate();
	}
	if (g_transport_and_bandwidth_globals.bandwidth_samples[0] >= 8)
	{
		g_transport_and_bandwidth_globals.bandwidth_samples[0] = 7;
		memmove(g_transport_and_bandwidth_globals.bandwidth_samples + 1, g_transport_and_bandwidth_globals.bandwidth_samples + 2, 7 * sizeof(long));
	}
	g_transport_and_bandwidth_globals.bandwidth_samples[1 + g_transport_and_bandwidth_globals.bandwidth_samples[0]] = sample->value;
	g_transport_and_bandwidth_globals.bandwidth_samples[0]++;
	bandwidth_estimate_recalculate();
	if (g_transport_and_bandwidth_globals.has_measured_rate && sample->value > g_transport_and_bandwidth_globals.estimated_bandwidth + ((s_estimate_configuration *)g_transport_and_bandwidth_globals.estimate_configuration)->probe_growth_margin)
	{
		g_transport_and_bandwidth_globals.bandwidth_samples[26]++;
		bandwidth_estimate_recalculate();
	}
	memcpy(global_preferences_globals.current.bandwidth_samples, g_transport_and_bandwidth_globals.bandwidth_samples, sizeof(g_transport_and_bandwidth_globals.bandwidth_samples));
	global_preferences_globals.dirty = true;
}

bool network_observer_get_bandwidth(s_network_observer *observer, long *sent, real *ratio, long *received);

// The observer puts the peak rate in sent and the smoothed rate in received, both in bits per second.
// After the minimum time, the sample qualifies if both rates meet the estimate or the fraction
// of unconstrained periods is below the configured limit.
// @retail 0x7f2a0
void bandwidth_estimate_end_measurement(void)
{
	if (g_transport_and_bandwidth_globals.is_measuring)
	{
		long sent;
		long received;
		real ratio;
		if (network_observer_get_bandwidth(g_transport_and_bandwidth_globals.observer, &sent, &ratio, &received))
		{
			long last = g_transport_and_bandwidth_globals.measurement_start_time;
			long now = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
			bool elapsed = now - last >= ((s_estimate_configuration *)g_transport_and_bandwidth_globals.estimate_configuration)->minimum_measurement_time;
			bool acceptable = ratio < *(real *)&((s_estimate_configuration *)g_transport_and_bandwidth_globals.estimate_configuration)->maximum_over_threshold_fraction;
			if (!g_transport_and_bandwidth_globals.has_loaded_samples)
			{
				memcpy(g_transport_and_bandwidth_globals.bandwidth_samples, global_preferences_globals.current.bandwidth_samples, sizeof(g_transport_and_bandwidth_globals.bandwidth_samples));
				g_transport_and_bandwidth_globals.has_loaded_samples = true;
				bandwidth_estimate_recalculate();
			}
			if (elapsed && (acceptable || (sent >= g_transport_and_bandwidth_globals.estimated_bandwidth && received >= g_transport_and_bandwidth_globals.estimated_bandwidth)))
			{
				// Slot 9 counts the pairs. Slots 10 through 17 hold peaks
				// and slots 18 through 25 hold smoothed rates.
				if (g_transport_and_bandwidth_globals.bandwidth_samples[9] >= 8)
				{
					g_transport_and_bandwidth_globals.bandwidth_samples[9] = 7;
					memmove(g_transport_and_bandwidth_globals.bandwidth_samples + 10, g_transport_and_bandwidth_globals.bandwidth_samples + 11, 7 * sizeof(long));
					memmove(g_transport_and_bandwidth_globals.bandwidth_samples + 18, g_transport_and_bandwidth_globals.bandwidth_samples + 19, g_transport_and_bandwidth_globals.bandwidth_samples[9] * sizeof(long));
				}
				g_transport_and_bandwidth_globals.bandwidth_samples[10 + g_transport_and_bandwidth_globals.bandwidth_samples[9]] = sent;
				g_transport_and_bandwidth_globals.bandwidth_samples[18 + g_transport_and_bandwidth_globals.bandwidth_samples[9]] = received;
				g_transport_and_bandwidth_globals.bandwidth_samples[9]++;
				g_transport_and_bandwidth_globals.bandwidth_samples[26] = 0;
				memcpy(global_preferences_globals.current.bandwidth_samples, g_transport_and_bandwidth_globals.bandwidth_samples, sizeof(g_transport_and_bandwidth_globals.bandwidth_samples));
				global_preferences_globals.dirty = true;
				bandwidth_estimate_recalculate();
			}
		}
		network_observer_reset_bandwidth(g_transport_and_bandwidth_globals.observer);
		g_transport_and_bandwidth_globals.is_measuring = false;
	}
}

// Measurement runs only while this machine hosts a distributed game in mode 5.
// @retail 0x7f070
void bandwidth_estimate_update(void)
{
	if (g_transport_and_bandwidth_globals.is_estimation_enabled && g_current_game_options && g_current_game_options->is_running)
	{
		long mode = g_current_game_options->mode;
		// The range check and the switch together match the original code.
		if (mode >= 4 && mode <= 5)
		{
			switch (mode)
			{
			case 2:
			case 4:
				break;
			default:
				if (!g_transport_and_bandwidth_globals.is_measuring)
					bandwidth_estimate_begin_measurement();
				return;
			}
		}
	}
	if (g_transport_and_bandwidth_globals.is_measuring)
		bandwidth_estimate_end_measurement();
}

/* The observer limits the rate to a range from its configured minimum to 1,048,576 bits per second.
   Without an estimate it treats the maximum as reliable. Each update resets the measurements
   and adjusts the number of players voice can reach. */
static inline void observer_pin_rate(s_network_observer *observer, long bandwidth, bool reliable)
{
	if (bandwidth == NONE)
	{
		observer->estimated_bandwidth = 0x100000;
		observer->estimate_is_reliable[0] = true;
	}
	else
	{
		long minimum = *(long *)((byte *)observer->configuration + 0x114);
		observer->estimated_bandwidth = bandwidth < minimum ? minimum : (bandwidth > 0x100000 ? 0x100000 : bandwidth);
		observer->estimate_is_reliable[0] = reliable;
	}
	network_observer_reset_bandwidth(observer);
	network_observer_set_voice_capacities(observer);
}

// The estimate starts at the lower of the average peak and the average smoothed rate less a reserve.
// Probes can supply a rate on their own or raise a measured rate in steps after the grace count.
// The highest player count the rate supports sets the limit. Without an estimate the limit stays at 16.
// @retail 0x7f410
void bandwidth_estimate_recalculate(void)
{
	long estimate = NONE;
	long level = 16;
	bool measured = false;
	if (!g_transport_and_bandwidth_globals.has_loaded_samples)
	{
		// Setting the flag before the recursive call limits the first load to one extra calculation.
		memcpy(g_transport_and_bandwidth_globals.bandwidth_samples, global_preferences_globals.current.bandwidth_samples, sizeof(g_transport_and_bandwidth_globals.bandwidth_samples));
		g_transport_and_bandwidth_globals.has_loaded_samples = true;
		bandwidth_estimate_recalculate();
	}
	if (g_transport_and_bandwidth_globals.is_estimation_enabled)
	{
		long sent = 0;
		long received = 0;
		long single = 0;
		if (g_transport_and_bandwidth_globals.bandwidth_samples[9] >= ((s_estimate_configuration *)g_transport_and_bandwidth_globals.estimate_configuration)->minimum_samples)
		{
			sent = samples_trimmed_mean(g_transport_and_bandwidth_globals.bandwidth_samples + 10, g_transport_and_bandwidth_globals.bandwidth_samples[9]);
			received = samples_trimmed_mean(g_transport_and_bandwidth_globals.bandwidth_samples + 18, g_transport_and_bandwidth_globals.bandwidth_samples[9]);
		}
		if (g_transport_and_bandwidth_globals.bandwidth_samples[0] > 0)
			single = samples_trimmed_mean(g_transport_and_bandwidth_globals.bandwidth_samples + 1, g_transport_and_bandwidth_globals.bandwidth_samples[0]);
		if (sent > 0)
		{
			estimate = sent <= received - ((s_estimate_configuration *)g_transport_and_bandwidth_globals.estimate_configuration)->reserve ?
				sent : received - ((s_estimate_configuration *)g_transport_and_bandwidth_globals.estimate_configuration)->reserve;
			long minimum = ((s_estimate_configuration *)g_transport_and_bandwidth_globals.estimate_configuration)->minimum;
			if (estimate <= minimum)
				estimate = minimum;
			measured = true;
			if (single > estimate && g_transport_and_bandwidth_globals.bandwidth_samples[26] > ((s_estimate_configuration *)g_transport_and_bandwidth_globals.estimate_configuration)->threshold)
			{
				long grown = (g_transport_and_bandwidth_globals.bandwidth_samples[26] - ((s_estimate_configuration *)g_transport_and_bandwidth_globals.estimate_configuration)->threshold) * ((s_estimate_configuration *)g_transport_and_bandwidth_globals.estimate_configuration)->step + estimate;
				if (grown > single) grown = single;
				estimate = grown;
			}
		}
		else if (single > 0)
		{
			long minimum = ((s_estimate_configuration *)g_transport_and_bandwidth_globals.estimate_configuration)->minimum;
			estimate = single > minimum ? single : minimum;
		}
		if (estimate != NONE)
		{
			level = 0;
			for (long i = 16; i > 0; i--)
			{
				if (estimate >= g_network_configuration.player_bandwidth_thresholds[i])
				{
					level = i;
					break;
				}
			}
		}
	}
	g_transport_and_bandwidth_globals.estimated_bandwidth = estimate;
	g_transport_and_bandwidth_globals.has_measured_rate = measured;
	g_transport_and_bandwidth_globals.player_limit = level;
	observer_pin_rate(g_transport_and_bandwidth_globals.observer, estimate, measured);
}
