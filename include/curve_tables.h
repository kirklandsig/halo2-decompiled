/* The curves of the game as tables of 1024 samples, where the bytes 0 to 255 stand for 0 to 1: periodic
   ones, such as waves and noise, and transitions from 0 to 1. */

#ifndef CURVE_TABLES_H
#define CURVE_TABLES_H

#include "base_definitions.h"

/* For nonnegative input the result lies between 0 and 1. */
real __fastcall curve_evaluate_periodic(short function_type, real input);

/* Clamps x to [0, 1]. */
real __fastcall curve_evaluate_transition(real x, short curve);

#endif
