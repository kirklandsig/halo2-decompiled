/* The smaller or larger of two values, and a value kept within limits. */

#ifndef VALUE_LIMITS_H
#define VALUE_LIMITS_H

/* Each argument can be evaluated twice. */
#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* A value that is not a number passes through. */
#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))

#endif
