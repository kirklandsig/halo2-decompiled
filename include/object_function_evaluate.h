/* Object functions turn named inputs into values for effects, tint colors and sounds. */

#ifndef OBJECT_FUNCTION_EVALUATE_H
#define OBJECT_FUNCTION_EVALUATE_H

#include "base_definitions.h"

struct s_object_function_definition;

/* Evaluates one function of an object's definition for a live object and returns whether it is on. The output
   is zero when off and clamped to [0, 1] when on. A script blend for the input name bypasses the curve,
   enable tests and clamp and returns true. */
bool __fastcall object_function_evaluate(s_object_function_definition const *function, long object_index, real *output_value);

#endif
