/* One frame of the main loop, from pending game requests and background work to the picture and the sound. */

#ifndef MAIN_LOOP_FRAME_H
#define MAIN_LOOP_FRAME_H

/* Runs one frame of the main loop. Handles game requests, input and background loading even while suspended.
   When not suspended, also updates the menus and network, runs the simulation if ready, presents the frame
   and updates sound. A stopped simulation clears rumble. */
void __fastcall main_loop_run_frame(void);

#endif
