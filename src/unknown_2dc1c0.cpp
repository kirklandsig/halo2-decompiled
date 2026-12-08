// @flags /O2 /GL- /GX
// Havok (third-party physics library): destroys an object holding an array of
// 8-byte elements, releasing the storage unless the array does not own it
// (top bit of the capacity).
#include "array_owner_2dc150.h"

// @retail 0x2dc190 deleting array_owner_2dc150
// @retail 0x2dc1c0 destructor array_owner_2dc150
