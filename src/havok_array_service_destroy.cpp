// @flags /O2 /GL- /GX
// Havok (third-party physics library): destroys an object holding an array of
// 8-byte elements, releasing the storage unless the array does not own it
// (top bit of the capacity).
#include "havok_array_service.h"

// @retail 0x2dc190 deleting c_havok_array_service
// @retail 0x2dc1c0 destructor c_havok_array_service
