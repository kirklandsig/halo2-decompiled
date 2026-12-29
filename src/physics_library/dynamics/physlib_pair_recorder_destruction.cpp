// @flags /O2 /GL-
// Deleting the pair recorder destroys its island list through c_physlib_island_recorder_storage.
// The list releases its buffer only if it outgrows the four slots inside the recorder.

#include "pair_island_recorder.h"

// @retail 0x30f2a0 deleting c_physlib_pair_island_recorder
