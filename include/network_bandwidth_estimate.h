/* The game estimates how many players this machine can host from connection probes and traffic measured
   while hosting. */

#ifndef NETWORK_BANDWIDTH_ESTIMATE_H
#define NETWORK_BANDWIDTH_ESTIMATE_H

#include "base_definitions.h"

struct s_network_observer;
struct s_estimate_configuration;
struct s_qos_result;

/* Drop the configured fraction from each end and return the integer mean. Supply at most 128 samples
   and leave at least one after trimming. */
long __fastcall samples_trimmed_mean(const long *samples, long count);

/* Stores pointers to the observer and settings, clears the in-memory samples and returns true. The first calculation
   reloads saved samples from preferences. Online logon enables estimation. */
bool __fastcall bandwidth_estimate_initialize(
	s_network_observer *observer, s_estimate_configuration *configuration);

/* Save the upstream rate in bits per second and recalculate the player limit. Replace the oldest probe
   when the history fills. */
void __stdcall bandwidth_estimate_add_probe_result(const s_qos_result *result);

/* Measurement runs only while this machine hosts a distributed game. */
void __fastcall bandwidth_estimate_update(void);

/* Start with the lower of the average peak upload rate and the average smoothed rate less a reserve.
   Probes can supply a missing estimate or raise it in steps. Without an estimate, including when
   estimation is disabled, allow a full session. Each calculation also resets the observer's bandwidth
   counters and updates its voice limits. */
void __fastcall bandwidth_estimate_recalculate(void);

#endif
