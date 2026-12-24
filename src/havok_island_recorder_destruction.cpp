// @flags /O2 /GL- /GX
// Havok (third-party physics library): the destructor of a pair handler that
// notes the groups its pairs reach.
#include "pair_island_recorder.h"

// Keeps the tracked collidable and space for four island pointers inside the pair recorder.
// @retail 0x30dc80
c_havok_island_recorder_storage::~c_havok_island_recorder_storage() {}
