/* port/macos/sound/host_faults_darwin.c: a call of the runtime's that the
   sound threads make, for build.py's programs. port/runtime/sse_fixup.c, which
   has it, is Linux on x86; here a thread gets no signal stack of its own, and
   0 says so. */
#include "../../runtime/host_faults.h"

int PORT_HOST_CALL port_host_fault_stack(void)
{
    return 0;
}
