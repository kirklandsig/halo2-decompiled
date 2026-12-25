/* Havok reuses the timing buffer by moving the write cursor back to the start without erasing the marks. */

#ifndef HAVOK_TIMING_BUFFER_REWIND_H
#define HAVOK_TIMING_BUFFER_REWIND_H

void __cdecl havok_timing_buffer_clear();

#endif
