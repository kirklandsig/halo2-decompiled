#include "transport_and_player_cache.h"
// @flags /O2 /arch:SSE /Gr
/* NETWORK_BANDWIDTH_ESTIMATE.CPP: the trimmed mean of a set of samples (lane D: called
   by the session's member latency summary and the observer) */

#include "base_definitions.h"
#include "globals.h"
#include "session_channel_observer.h"
#include "network_configuration_records.h"
#include "saved_preferences.h"
#include "real_math_types.h"
#include <xtl.h>
#include <string.h>

/* the fraction of the samples dropped at each end */


struct s_network_observer;
void network_observer_reset_bandwidth(s_network_observer *observer);












/* sorts the samples, drops the given fraction of them at each end and returns
   the mean of the rest */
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

// Clears the bandwidth estimate and keeps the observer and the settings it works with.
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

// Starts a measurement: restarts the bandwidth counters of the observer and notes the time.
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

// Adds the upstream rate of a probe to the saved samples and works the estimate out again.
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

// Ends a measurement and saves its two rates as a sample if it ran long enough and can be relied on.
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

// Starts a measurement when this machine hosts an online game and ends it when it no longer does.
// @retail 0x7f070
void bandwidth_estimate_update(void)
{
	if (g_transport_and_bandwidth_globals.is_estimation_enabled && g_current_game_options && g_current_game_options->is_running)
	{
		long mode = g_current_game_options->mode;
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

/* stores a bandwidth estimate in the observer, pinned between the observer's
   minimum and 0x100000 (0x100000 and reliable when there is no estimate),
   and restarts its bandwidth measurement */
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

// Works out the bandwidth and its level from the saved samples and gives it to the observer.
// @retail 0x7f410
void bandwidth_estimate_recalculate(void)
{
	long estimate = NONE;
	long level = 16;
	bool measured = false;
	if (!g_transport_and_bandwidth_globals.has_loaded_samples)
	{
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
