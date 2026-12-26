/* Sets up squads, paths and flocks for a newly loaded section of the level (structure BSP). */

#ifndef AI_BSP_INITIALIZATION_H
#define AI_BSP_INITIALIZATION_H

/* Reassigns actors, binds paths to placed objects and creates flocks for the new section.
   Does nothing while AI is inactive.
   Bind squads with a current or returning member that can activate here.
   Only bound squads shed members that cannot activate. Suspend all active squads.
   Let unassigned actors rejoin their previous squad where possible, then put them all to sleep. */
void ai_reassign_squads_and_flocks();

#endif
