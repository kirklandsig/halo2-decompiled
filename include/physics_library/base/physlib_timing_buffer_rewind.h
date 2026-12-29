/* The physics library reuses the timing buffer by moving the write cursor back to the start without erasing the
   marks. */

#ifndef PHYSLIB_TIMING_BUFFER_REWIND_H
#define PHYSLIB_TIMING_BUFFER_REWIND_H

void __cdecl physlib_timing_buffer_clear();

#endif
