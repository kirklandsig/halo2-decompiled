/* The evaluation of one function of an object definition, which turns a value of the object into another
   value that drives effects, colors, sounds and the like. */

#ifndef OBJECT_FUNCTION_EVALUATE_H
#define OBJECT_FUNCTION_EVALUATE_H

#include "base_definitions.h"

struct s_object_function_ab;

/* Returns whether the function is on. The output is zero when off and clamped to [0, 1] when on. A script
   blend for the input name bypasses the curve, enable tests and clamp and returns true. */
bool __fastcall object_function_evaluate(s_object_function_ab const *function, long object_index, real *out);

#endif
