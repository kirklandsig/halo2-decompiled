/* Accumulate the two sums in the RFC 1950 container. */
#include "format.h"

dword __stdcall function_2ce7b0(dword checksum, const byte *buffer, dword size)
{
    if (!buffer)
        return 1;
    dword first = checksum & 0xffff;
    dword second = checksum >> 16;
    while (size) {
        /* Even all bytes set to 255 fit in the second sum over this span. */
        unsigned count = size > 4096 ? 4096 : size;
        size -= count;
        while (count--) {
            first += *buffer++;
            second += first;
        }
        first %= 65521;
        second %= 65521;
    }
    return second << 16 | first;
}
