/* Sets up squads, paths and flocks for a newly loaded section of the level (structure BSP). */

#ifndef AI_BSP_INITIALIZATION_H
#define AI_BSP_INITIALIZATION_H

/* Reassigns actors, binds paths to placed objects and creates flocks for the new section.
   Does nothing while AI is inactive.
   Assign a squad to this section if a member or an unassigned actor meant for it can activate here.
   For activation, the root object of the actor's unit or of a creature in its swarm must be inside
   the structure and must not have been removed from the world.
   Move members that cannot activate from those squads to the unassigned list. Suspend all active squads.
   Let unassigned actors that can activate join their intended squad if it belongs to this section.
   Put each actor on the list to sleep, even if it joins a squad. */
void ai_reassign_squads_and_flocks();

#endif
