/* The smaller or larger of two values, and a value kept within limits. */

#ifndef VALUE_LIMITS_H
#define VALUE_LIMITS_H

/* Each argument can be evaluated twice. */
#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* PIN keeps n between floor and ceiling. A value that is not a number passes through.
   n can be evaluated three times and each limit twice. */
#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))

/* PIN for reals as a function, which evaluates each argument once. */
static inline real pin_real(real sample, real lower, real upper)
{
	return sample < lower ? lower : (sample > upper ? upper : sample);
}

#endif
