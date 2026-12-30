/* The Linux window test can advance the steady clock between frames
   while measuring real work. Once it starts the test clock, only
   window_test_advance moves time forward. Each mode runs in a fresh process. */
#ifndef PORT_WINDOW_TEST_CLOCK_H
#define PORT_WINDOW_TEST_CLOCK_H

#include "window.h"

#ifdef __cplusplus
extern "C" {
#endif

void PORT_WINDOW_CALL window_test_clock_start(void);
void PORT_WINDOW_CALL window_test_advance(unsigned microseconds);

#ifdef __cplusplus
}
#endif

#endif
