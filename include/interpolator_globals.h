/* The game reserves space once for up to 16 scenario interpolators. */

#ifndef INTERPOLATOR_GLOBALS_H
#define INTERPOLATOR_GLOBALS_H

void interpolators_initialize(void);
void interpolators_dispose(void);
void interpolators_reset_for_map(void);

#endif
