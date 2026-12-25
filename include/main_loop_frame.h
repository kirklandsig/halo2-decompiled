/* Each frame starts with pending game requests and background work. */

#ifndef MAIN_LOOP_FRAME_H
#define MAIN_LOOP_FRAME_H

/* The loop handles map and save requests before reading input. Even with the simulation stopped, it sends
   network updates, clears controller rumble and updates the display and sound. */
void __fastcall main_loop_run_frame(void);

#endif
