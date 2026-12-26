// @flags /O2 /GL- /GX
// The pair recorder holds four island pointers inline. Its array destructor releases any extra
// storage when the recorder goes out of scope.
#include "pair_island_recorder.h"

// @retail 0x30dc80
c_havok_island_recorder_storage::~c_havok_island_recorder_storage()
{
}
