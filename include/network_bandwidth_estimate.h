/* The game estimates how many players this machine can host from connection probes and traffic measured
   while hosting. */

#ifndef NETWORK_BANDWIDTH_ESTIMATE_H
#define NETWORK_BANDWIDTH_ESTIMATE_H

#include "base_definitions.h"

struct s_network_observer;
struct s_estimate_configuration;
struct s_qos_result;

/* Bandwidth estimates, session latency and connection quality use the same trimmed mean. */
long __fastcall samples_trimmed_mean(const long *samples, long count);

/* Online logon enables the estimate. */
bool __fastcall bandwidth_estimate_initialize(
	s_network_observer *observer, s_estimate_configuration *configuration);

/* A quality probe to another machine has measured how fast this one can send. */
void __stdcall bandwidth_estimate_add_probe_result(const s_qos_result *result);

/* Measurement runs only while this machine hosts a distributed game. */
void __fastcall bandwidth_estimate_update(void);

/* The estimate starts at the lower of the average peak and the average smoothed rate less a reserve. */
void __fastcall bandwidth_estimate_recalculate(void);

#endif
