// @flags /O2 /GL- /GX
// Havok (third-party physics library): destroys the service that keeps a list of 8-byte elements. The code
// comes from the classes in the header; the list's storage is released if the list owns it.
#include "havok_array_service.h"

// @retail 0x2dc190 deleting c_havok_array_service
// @retail 0x2dc1c0 destructor c_havok_array_service
