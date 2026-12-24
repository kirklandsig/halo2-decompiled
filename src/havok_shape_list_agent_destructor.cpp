// @flags /O2 /GL- /GX
// Havok (third-party physics library): destroys the list of child objects kept
// for a pair of shapes (list_2eda30), releasing its array's storage unless the
// array does not own it. Retail's table 0x412c08 holds the deleting destructor.
#include "child_list_2edd00.h"

// @retail 0x2ede70 destructor list_2eda30
// @retail 0x2ee070 deleting list_2eda30
