/* port/runtime/windows/malloc.h supplies the runtime's host layer in place of <malloc.h> for
   Windows builds of the port's host code. Clang's vector headers (<xmmintrin.h>) find this
   header on the include path after port/platform. */
#include "../host_windows.h"
