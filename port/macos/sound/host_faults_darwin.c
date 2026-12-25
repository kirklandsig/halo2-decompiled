/* port/runtime/sse_fixup.c, which has this call, is Linux on x86. The sound
   threads run without an alternate signal stack here until the Mac runtime
   has its own: 0 is the header's "it has none". */
#include "../../runtime/host_faults.h"

int PORT_HOST_CALL port_host_fault_stack(void)
{
    return 0;
}
