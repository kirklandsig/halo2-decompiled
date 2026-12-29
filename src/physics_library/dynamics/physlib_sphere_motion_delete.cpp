// @flags /O2 /GL-
// The deleting destructor for sphere motion destroys the object and frees its storage when requested.
#include "sphere_motion.h"

// @retail 0x31a890 deleting c_physlib_sphere_motion
