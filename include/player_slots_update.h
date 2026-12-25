/* Each update sends controller input to the menus, tracks connected devices and refreshes the status shown
   to friends and clan details for the four local player slots. */

#ifndef PLAYER_SLOTS_UPDATE_H
#define PLAYER_SLOTS_UPDATE_H

/* Dispatches one queued event even when menu input is blocked. Only an empty queue allows fresh input. The
   first clan returned starts a member lookup and triggers a session update without waiting for that
   lookup to finish. */
void __fastcall player_slots_update();

#endif
