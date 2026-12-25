/* The game estimates how many players this machine can host from connection probes and traffic measured
   while hosting. */

#ifndef NETWORK_BANDWIDTH_ESTIMATE_H
#define NETWORK_BANDWIDTH_ESTIMATE_H

#include "base_definitions.h"

struct s_network_observer;

/* Bandwidth estimates, session latency and connection quality use the same trimmed mean. */
long __fastcall samples_trimmed_mean(const long *samples, long count);

/* The trim fraction is the first field of the estimate settings. Online logon enables estimation. */
bool __fastcall bandwidth_estimate_initialize(s_network_observer *observer, real *trim);

/* Slots 1 through 8 hold probe upload rates, with their count in slot 0. Slot 26 counts probes that beat
   the measured estimate by more than the configured margin. */
void __stdcall bandwidth_estimate_add_probe_result(const byte *data);

/* Measurement runs only while this machine hosts a distributed game in mode 5. */
void __fastcall bandwidth_estimate_update(void);

/* The estimate starts at the lower of the average peak and the average smoothed rate less a reserve. */
void __fastcall bandwidth_estimate_recalculate(void);

#endif
