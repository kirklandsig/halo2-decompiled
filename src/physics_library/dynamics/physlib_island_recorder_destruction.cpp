// @flags /O2 /GL- /GX
// The pair recorder's array destructor releases any extra storage when the recorder goes out of scope.
// The first four island pointers fit inside the recorder.
#include "pair_island_recorder.h"

// @retail 0x30dc80
c_physlib_island_recorder_storage::~c_physlib_island_recorder_storage()
{
}
