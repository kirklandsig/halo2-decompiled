/* When a structure BSP loads, reassign squad members, bind paths to placed objects and create flocks. */

#ifndef AI_BSP_INITIALIZATION_H
#define AI_BSP_INITIALIZATION_H

/* While AI is active, bind squads with a current or returning member that can activate here.
   Only bound squads shed members that cannot activate. Suspend all active squads.
   Let unassigned actors rejoin their previous squad where possible, then put them all to sleep. */
void ai_reassign_squads_and_flocks();

#endif
