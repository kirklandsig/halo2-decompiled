// @flags /O2 /GL-
// Havok identifies motion that uses the solver's mean velocities as kind 5.
#include "havok_diagonal_motion.h"

// @retail 0x31a860
long c_havok_mean_velocity_motion::kind()
{
    return 5;
}
