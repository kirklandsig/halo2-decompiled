/* Network streams retire old sequence numbers from a circular buffer. */

#ifndef SEQUENCE_WINDOW_H
#define SEQUENCE_WINDOW_H

#include "base_definitions.h"

struct s_sequence_window;

/* Retires entries through sequence, inclusive. An already retired sequence does nothing.
   Advancing by more than the entry count moves only the lower bound, leaving head and count intact. */
void __fastcall sequence_window_advance_to(s_sequence_window *window, long sequence);

#endif
