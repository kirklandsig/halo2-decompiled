/* Check the pointer arguments of an indirect call through the host pass.
   After build_host.py, build and run with the same clang:
     clang -O1 -fpass-plugin=build/port/macos/host_bias.dylib port/macos/test/host_bias_test.c -o build/host_bias_test
     build/host_bias_test */
#include <assert.h>
#include <stdint.h>
#include "../pass/guest_bias.h"

/* Return the address the callee actually received, without dereferencing it. */
static uintptr_t address(void *pointer)
{
    return (uintptr_t)pointer;
}

static uintptr_t (*volatile indirect)(void *) = address;

int main(void)
{
    assert(indirect(0) == 0);
    assert(indirect((void *)0xffff) == 0xffff);
    assert(indirect((void *)0x10000) == (GUEST_BIAS | 0x10000));
    assert(indirect((void *)0xffffffff) == (GUEST_BIAS | 0xffffffff));
    assert(indirect((void *)0x100000000ULL) == 0x100000000ULL);
    return 0;
}
