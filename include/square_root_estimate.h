/* Constant for a bit-level square root estimate on a positive real. */

#ifndef SQUARE_ROOT_ESTIMATE_H
#define SQUARE_ROOT_ESTIMATE_H

/* Add after shifting a positive real's bits right by one to estimate its square root.
   The shift halves the exponent, but also the bias of 127 that is stored with it. This constant puts the lost
   half of the bias back. It equals the bits of 1.0f (0x3f800000) shifted right by one. */
#define k_square_root_exponent_bias 0x1fc00000

#endif
