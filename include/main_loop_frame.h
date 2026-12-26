/* Each frame starts with pending game requests and background work. */

#ifndef MAIN_LOOP_FRAME_H
#define MAIN_LOOP_FRAME_H

/* Handles game requests, input and background loading even while suspended. Otherwise updates the menus and
   network, runs the simulation if ready, presents the frame and updates sound. A stopped simulation clears
   rumble. */
void __fastcall main_loop_run_frame(void);

#endif
