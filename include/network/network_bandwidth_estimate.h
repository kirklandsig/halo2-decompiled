/* The game estimates how many players this machine can host from connection probes and traffic measured
   while hosting. */

#ifndef NETWORK_BANDWIDTH_ESTIMATE_H
#define NETWORK_BANDWIDTH_ESTIMATE_H

#include "base_definitions.h"

struct s_network_observer;
struct s_estimate_configuration;
struct s_qos_result;

/* Return the integer mean without the configured fraction of the lowest and the same fraction of the highest
   values. The samples can come in any order. Supply at most 128 samples and leave at least one after trimming. */
long __fastcall samples_trimmed_mean(const long *samples, long count);

/* Stores pointers to the observer and settings, clears the in-memory samples and returns true. The first calculation
   reloads saved samples from preferences. Online logon enables estimation. */
bool __fastcall bandwidth_estimate_initialize(
	s_network_observer *observer, s_estimate_configuration *configuration);

/* Save the upstream rate in bits per second and recalculate the player limit. Replace the oldest probe
   when the history fills. */
void __stdcall bandwidth_estimate_add_probe_result(const s_qos_result *result);

/* Start a measurement when this machine begins to host a distributed game and end it when the hosting ends. */
void __fastcall bandwidth_estimate_update(void);

/* Work out the upload rate and the player limit from the saved samples. With enough hosting measurements,
   average the peak and smoothed upload rates separately. If the average peak is positive, subtract the reserve
   from the smoothed average and start with the lower of the two rates. Probes can supply a missing estimate or raise it
   in steps. Without an estimate, including when estimation is disabled, allow a full session. Each calculation
   also resets the observer's bandwidth counters and updates its voice limits. */
void __fastcall bandwidth_estimate_recalculate(void);

#endif
