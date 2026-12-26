/* port/runtime/windows/malloc.h: supplies the runtime's host layer in place of <malloc.h> for
   Windows builds of the port's host code. Clang's vector headers (<xmmintrin.h>) find this
   header because its folder comes first on the include path. */
#include "../host_windows.h"
