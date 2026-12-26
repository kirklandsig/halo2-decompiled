/* port/macos/sound/host_faults_darwin.c: a stand-in for the runtime's signal
   stack setup for sound threads in build.py's programs. port/runtime/sse_fixup.c
   is for Linux on x86. Here the call returns 0 without setting up or checking an alternate stack. */
#include "../../runtime/host_faults.h"

int PORT_HOST_CALL port_host_fault_stack(void)
{
    return 0;
}
