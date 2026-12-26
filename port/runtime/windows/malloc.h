/* port/runtime/windows/malloc.h: for a Windows build of the port's host code. clang's vector
   headers (<xmmintrin.h>) ask for <malloc.h> there and find this one (the folder comes first on
   the include path): its names come from the runtime's host layer like all others. */
#include "../host_windows.h"
