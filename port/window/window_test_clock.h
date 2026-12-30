/* Let Linux window tests advance the steady clock between frames.
   The clock measures real work until window_test_clock_freeze stops it.
   Then only window_test_advance moves it. Each mode runs in a fresh process. */
#ifndef PORT_WINDOW_TEST_CLOCK_H
#define PORT_WINDOW_TEST_CLOCK_H

#include "window.h"

#ifdef __cplusplus
extern "C" {
#endif

void PORT_WINDOW_CALL window_test_clock_freeze(void);
void PORT_WINDOW_CALL window_test_advance(unsigned microseconds);

#ifdef __cplusplus
}
#endif

#endif
