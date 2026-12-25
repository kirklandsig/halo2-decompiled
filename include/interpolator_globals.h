/* The game reserves space once for up to 16 scenario interpolators. */

#ifndef INTERPOLATOR_GLOBALS_H
#define INTERPOLATOR_GLOBALS_H

void scenario_ramps_initialize(void);
void scenario_ramps_dispose(void);
void scenario_ramps_reset_for_map(void);

#endif
