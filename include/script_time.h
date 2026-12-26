#ifndef SCRIPT_TIME_H
#define SCRIPT_TIME_H

// Script durations use a fixed clock even if the simulation tick rate changes.
#define k_script_ticks_per_second 30.0f
#define k_seconds_per_script_tick (1.0f / k_script_ticks_per_second)

#endif
