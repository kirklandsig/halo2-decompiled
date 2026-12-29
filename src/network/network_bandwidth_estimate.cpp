// @flags /O2 /arch:SSE /Gr
/* The game estimates how many players this machine can host from connection probes and
   traffic measured while hosting. Start at bandwidth_estimate_recalculate to see how the
   samples determine the upload rate and player limit. Saved preferences hold the last eight
   samples of each kind. A probe here measures connection quality at online sign-in.
   The observer manages the channels to other machines and uses the estimate to set its traffic budget
   and voice limits. Its own probes test a higher send limit. */

#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include "globals.h"
#include "session_channel_observer.h"
#include "network_configuration_records.h"
#include "saved_preferences.h"
#include "real_math_types.h"
#include <xtl.h>
#include <string.h>
#include "network_bandwidth_estimate.h"
#include "network_qos.h"
#include "network_session_records.h"
#include "game_loop.h"

/* Bandwidth estimates, session latency and connection quality use the same trimmed mean.
   The configured fraction comes off each end of the sorted samples. Callers must supply
   at most k_trimmed_mean_maximum_samples and leave at least one after trimming. */
enum
{
	k_trimmed_mean_maximum_samples = 128,
	k_maximum_bandwidth_estimate = 1024 * 1024  /* bits per second */
};

// Gives the integer mean of the samples that remain after trimming. The samples can come in any order.
// They are sorted here, unless the configured fraction of the count comes to less than one sample.
// @retail 0x7f190
long samples_trimmed_mean(const long *samples, long count)
{
	long sorted[k_trimmed_mean_maximum_samples];
	long trim = real_truncate(count * g_transport_and_bandwidth_globals.estimate_configuration->sample_trim_fraction);
	long used;
	long total;
	long i;

	if (trim > 0)
	{
		for (used = 0; used < count; used++)
		{
			for (long slot = used; slot >= 0; slot--)
			{
				if (slot <= 0 || sorted[slot - 1] <= samples[used])
				{
					sorted[slot] = samples[used];
					break;
				}
				sorted[slot] = sorted[slot - 1];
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

// Set up the bandwidth estimator with the observer and its configuration and return true.
// Online logon enables estimation.
// @retail 0x7f020
bool bandwidth_estimate_initialize(s_network_observer *observer, s_estimate_configuration *configuration)
{
	g_transport_and_bandwidth_globals.observer = observer;
	g_transport_and_bandwidth_globals.is_estimation_enabled = false;
	g_transport_and_bandwidth_globals.has_measured_rate = false;
	g_transport_and_bandwidth_globals.has_loaded_samples = false;
	g_transport_and_bandwidth_globals.estimate_configuration = configuration;
	g_transport_and_bandwidth_globals.estimated_bandwidth = NONE;
	g_transport_and_bandwidth_globals.player_limit = MAXIMUM_PLAYERS_PER_SESSION;
	memset(g_transport_and_bandwidth_globals.bandwidth_samples, 0,
		sizeof(g_transport_and_bandwidth_globals.bandwidth_samples));
	g_transport_and_bandwidth_globals.is_estimator_initialized = true;
	return true;
}

// Start measuring traffic while this machine hosts a game.
// If the estimator is initialized, reset the observer counters and record the network time in milliseconds.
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

// Adds the upload rate from a probe to the saved history and works out the estimate again. A full list loses its
// oldest rate. A probe that beats a measured estimate by more than the configured margin also adds to a count
// that lets bandwidth_estimate_recalculate raise the rate.
// @retail 0x7f0d0
void __stdcall bandwidth_estimate_add_probe_result(const s_qos_result *result)
{
	if (!g_transport_and_bandwidth_globals.has_loaded_samples)
	{
		memcpy(g_transport_and_bandwidth_globals.bandwidth_samples, global_preferences_globals.current.bandwidth_samples,
			sizeof(g_transport_and_bandwidth_globals.bandwidth_samples));
		g_transport_and_bandwidth_globals.has_loaded_samples = true;
		bandwidth_estimate_recalculate();
	}
	if (g_transport_and_bandwidth_globals.bandwidth_samples[k_probe_rate_count_slot] >= k_bandwidth_sample_limit)
	{
		g_transport_and_bandwidth_globals.bandwidth_samples[k_probe_rate_count_slot] = k_bandwidth_sample_limit - 1;
		memmove(g_transport_and_bandwidth_globals.bandwidth_samples + k_probe_rates_slot,
			g_transport_and_bandwidth_globals.bandwidth_samples + k_probe_rates_slot + 1,
			(k_bandwidth_sample_limit - 1) * sizeof(long));
	}
	g_transport_and_bandwidth_globals.bandwidth_samples[k_probe_rates_slot +
		g_transport_and_bandwidth_globals.bandwidth_samples[k_probe_rate_count_slot]] = result->upstream_bits_per_second;
	g_transport_and_bandwidth_globals.bandwidth_samples[k_probe_rate_count_slot]++;
	bandwidth_estimate_recalculate();
	if (g_transport_and_bandwidth_globals.has_measured_rate && result->upstream_bits_per_second >
		g_transport_and_bandwidth_globals.estimated_bandwidth +
		g_transport_and_bandwidth_globals.estimate_configuration->probe_growth_margin)
	{
		g_transport_and_bandwidth_globals.bandwidth_samples[k_faster_probe_count_slot]++;
		bandwidth_estimate_recalculate();
	}
	memcpy(global_preferences_globals.current.bandwidth_samples, g_transport_and_bandwidth_globals.bandwidth_samples,
		sizeof(g_transport_and_bandwidth_globals.bandwidth_samples));
	global_preferences_globals.dirty = true;
}

// End the hosting measurement and save the observer's peak and smoothed rates if the sample qualifies.
// After the minimum time, both rates must meet the estimate or the fraction of unconstrained periods
// must be below the configured limit.
// A period is unconstrained when more than the configured share of active channels meet their packet
// rate targets without the budget holding them back, or meet those targets at the configured delivery
// rate while the budget limits them.
// @retail 0x7f2a0
void bandwidth_estimate_end_measurement(void)
{
	if (g_transport_and_bandwidth_globals.is_measuring)
	{
		long peak_rate;
		long smoothed_rate;
		real unconstrained_fraction;
		if (network_observer_get_bandwidth(g_transport_and_bandwidth_globals.observer,
			&peak_rate, &unconstrained_fraction, &smoothed_rate))
		{
			long start_time = g_transport_and_bandwidth_globals.measurement_start_time;
			long now = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
			bool long_enough = now - start_time >=
				g_transport_and_bandwidth_globals.estimate_configuration->minimum_measurement_time;
			bool constrained_often_enough = unconstrained_fraction <
				g_transport_and_bandwidth_globals.estimate_configuration->maximum_unconstrained_fraction;
			if (!g_transport_and_bandwidth_globals.has_loaded_samples)
			{
				memcpy(g_transport_and_bandwidth_globals.bandwidth_samples, global_preferences_globals.current.bandwidth_samples,
					sizeof(g_transport_and_bandwidth_globals.bandwidth_samples));
				g_transport_and_bandwidth_globals.has_loaded_samples = true;
				bandwidth_estimate_recalculate();
			}
			if (long_enough && (constrained_often_enough ||
				(peak_rate >= g_transport_and_bandwidth_globals.estimated_bandwidth &&
				smoothed_rate >= g_transport_and_bandwidth_globals.estimated_bandwidth)))
			{
				// Remove the oldest peak and smoothed rate together.
				if (g_transport_and_bandwidth_globals.bandwidth_samples[k_measurement_count_slot] >= k_bandwidth_sample_limit)
				{
					g_transport_and_bandwidth_globals.bandwidth_samples[k_measurement_count_slot] = k_bandwidth_sample_limit - 1;
					memmove(g_transport_and_bandwidth_globals.bandwidth_samples + k_peak_rates_slot,
						g_transport_and_bandwidth_globals.bandwidth_samples + k_peak_rates_slot + 1,
						(k_bandwidth_sample_limit - 1) * sizeof(long));
					memmove(g_transport_and_bandwidth_globals.bandwidth_samples + k_smoothed_rates_slot,
						g_transport_and_bandwidth_globals.bandwidth_samples + k_smoothed_rates_slot + 1,
						g_transport_and_bandwidth_globals.bandwidth_samples[k_measurement_count_slot] * sizeof(long));
				}
				g_transport_and_bandwidth_globals.bandwidth_samples[k_peak_rates_slot +
					g_transport_and_bandwidth_globals.bandwidth_samples[k_measurement_count_slot]] = peak_rate;
				g_transport_and_bandwidth_globals.bandwidth_samples[k_smoothed_rates_slot +
					g_transport_and_bandwidth_globals.bandwidth_samples[k_measurement_count_slot]] = smoothed_rate;
				g_transport_and_bandwidth_globals.bandwidth_samples[k_measurement_count_slot]++;

				// Start counting faster probes against the new measurement.
				g_transport_and_bandwidth_globals.bandwidth_samples[k_faster_probe_count_slot] = 0;
				memcpy(global_preferences_globals.current.bandwidth_samples,
					g_transport_and_bandwidth_globals.bandwidth_samples,
					sizeof(g_transport_and_bandwidth_globals.bandwidth_samples));
				global_preferences_globals.dirty = true;
				bandwidth_estimate_recalculate();
			}
		}
		network_observer_reset_bandwidth(g_transport_and_bandwidth_globals.observer);
		g_transport_and_bandwidth_globals.is_measuring = false;
	}
}

// Starts a measurement when this machine begins to host a distributed game and ends it when the hosting ends.
// @retail 0x7f070
void bandwidth_estimate_update(void)
{
	if (g_transport_and_bandwidth_globals.is_estimation_enabled && g_current_game && g_current_game->is_running)
	{
		long mode = g_current_game->simulation_mode;
		// The range check and the switch together match the original code.
		if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority)
		{
			switch (mode)
			{
			case _simulation_synchronous_client:
			case _simulation_distributed_client:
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

/* Gives the observer the estimated upload rate, limited to the range from its configured minimum to
   k_maximum_bandwidth_estimate. Without an estimate (NONE) it gets the maximum, marked as reliable.
   Each call resets the observer's bandwidth measurements. If voice is initialized, it also sets the limits
   on how many machines can receive voice directly in a game and in the lobby. */
static inline void observer_pin_rate(s_network_observer *observer, long bandwidth, bool reliable)
{
	if (bandwidth == NONE)
	{
		observer->estimated_bandwidth = k_maximum_bandwidth_estimate;
		observer->estimate_is_reliable[0] = true;
	}
	else
	{
		long minimum = observer->configuration->minimum_observer_bandwidth;
		observer->estimated_bandwidth = bandwidth < minimum ? minimum :
			(bandwidth > k_maximum_bandwidth_estimate ? k_maximum_bandwidth_estimate : bandwidth);
		observer->estimate_is_reliable[0] = reliable;
	}
	network_observer_reset_bandwidth(observer);
	network_observer_set_voice_capacities(observer);
}

// Works out the upload rate of this machine and the largest number of players it can host.
// When estimation is disabled, the estimate stays at NONE regardless of the saved samples.
// Otherwise, with enough hosting measurements and a positive average peak, the rate starts at that peak or at the
// average
// smoothed rate less a reserve, whichever is lower. The reserve comes off the smoothed rate only.
// Otherwise a positive average probe rate supplies the estimate. Without either, the estimate stays at NONE.
// In both cases that give an estimate, the rate is at least the configured minimum.
// Probes can also raise a measured rate. bandwidth_estimate_add_probe_result counts each probe that beats the
// estimate by more than the configured margin. The first few, up to the configured grace count, leave the rate
// alone. Each one after that adds a step, but never past the average rate of the probes. A new hosting
// measurement sets the count back to zero.
// The highest player count the rate supports sets the limit. Without an estimate the limit stays at 16.
// @retail 0x7f410
void bandwidth_estimate_recalculate(void)
{
	long estimate = NONE;
	long player_limit = MAXIMUM_PLAYERS_PER_SESSION;
	bool measured = false;
	if (!g_transport_and_bandwidth_globals.has_loaded_samples)
	{
		// Setting the flag before the recursive call limits the first load to one extra calculation.
		memcpy(g_transport_and_bandwidth_globals.bandwidth_samples, global_preferences_globals.current.bandwidth_samples,
			sizeof(g_transport_and_bandwidth_globals.bandwidth_samples));
		g_transport_and_bandwidth_globals.has_loaded_samples = true;
		bandwidth_estimate_recalculate();
	}
	if (g_transport_and_bandwidth_globals.is_estimation_enabled)
	{
		// Trim and average the two hosting rates separately.
		long peak_rate = 0;
		long smoothed_rate = 0;
		long probe_rate = 0;
		if (g_transport_and_bandwidth_globals.bandwidth_samples[k_measurement_count_slot] >=
			g_transport_and_bandwidth_globals.estimate_configuration->minimum_sample_count)
		{
			peak_rate = samples_trimmed_mean(g_transport_and_bandwidth_globals.bandwidth_samples + k_peak_rates_slot,
				g_transport_and_bandwidth_globals.bandwidth_samples[k_measurement_count_slot]);
			smoothed_rate = samples_trimmed_mean(g_transport_and_bandwidth_globals.bandwidth_samples + k_smoothed_rates_slot,
				g_transport_and_bandwidth_globals.bandwidth_samples[k_measurement_count_slot]);
		}
		if (g_transport_and_bandwidth_globals.bandwidth_samples[k_probe_rate_count_slot] > 0)
			probe_rate = samples_trimmed_mean(g_transport_and_bandwidth_globals.bandwidth_samples + k_probe_rates_slot,
				g_transport_and_bandwidth_globals.bandwidth_samples[k_probe_rate_count_slot]);

		if (peak_rate > 0)
		{
			estimate = peak_rate <= smoothed_rate - g_transport_and_bandwidth_globals.estimate_configuration->bandwidth_reserve ?
				peak_rate : smoothed_rate - g_transport_and_bandwidth_globals.estimate_configuration->bandwidth_reserve;
			long minimum = g_transport_and_bandwidth_globals.estimate_configuration->minimum_bandwidth_estimate;
			if (estimate <= minimum)
				estimate = minimum;
			measured = true;

			// Count only faster probes beyond the grace period when raising the estimate.
			if (probe_rate > estimate && g_transport_and_bandwidth_globals.bandwidth_samples[k_faster_probe_count_slot] >
				g_transport_and_bandwidth_globals.estimate_configuration->probe_grace_count)
			{
				long increased_rate = (g_transport_and_bandwidth_globals.bandwidth_samples[k_faster_probe_count_slot] -
					g_transport_and_bandwidth_globals.estimate_configuration->probe_grace_count) *
					g_transport_and_bandwidth_globals.estimate_configuration->estimate_growth_step + estimate;
				if (increased_rate > probe_rate)
					increased_rate = probe_rate;
				estimate = increased_rate;
			}
		}
		else if (probe_rate > 0)
		{
			long minimum = g_transport_and_bandwidth_globals.estimate_configuration->minimum_bandwidth_estimate;
			estimate = probe_rate > minimum ? probe_rate : minimum;
		}

		// Find the largest game this host can support.
		if (estimate != NONE)
		{
			player_limit = 0;
			for (long players = MAXIMUM_PLAYERS_PER_SESSION; players > 0; players--)
			{
				if (estimate >= g_network_configuration.player_bandwidth_thresholds[players])
				{
					player_limit = players;
					break;
				}
			}
		}
	}
	g_transport_and_bandwidth_globals.estimated_bandwidth = estimate;
	g_transport_and_bandwidth_globals.has_measured_rate = measured;
	g_transport_and_bandwidth_globals.player_limit = player_limit;
	observer_pin_rate(g_transport_and_bandwidth_globals.observer, estimate, measured);
}
