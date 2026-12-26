/* port/runtime/windows/sys/types.h: for a Windows build of the port's host code. Code that asks for
   <sys/types.h> gets this header, since the folder comes first on the include path, and with it
   every C and POSIX name that the runtime's host layer has. */
#include "../../host_windows.h"
