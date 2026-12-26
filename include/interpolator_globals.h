/* The game keeps values and timers for up to 16 scenario interpolators and remembers the last name found. */

#ifndef INTERPOLATOR_GLOBALS_H
#define INTERPOLATOR_GLOBALS_H

/* Reserves the interpolators in game state. */
void interpolators_initialize(void);

/* Drops the pointer to the reserved block. */
void interpolators_dispose(void);

/* Clears the values, timers and last name if the block is present. */
void interpolators_reset_for_map(void);

#endif
