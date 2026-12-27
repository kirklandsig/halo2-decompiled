/* The AI updates each flock once per tick. */

#ifndef FLOCK_ITERATION_H
#define FLOCK_ITERATION_H

/* Updates each flock once. Stops as soon as the AI is inactive, even before the first flock. */
void __fastcall flock_update_all();

#endif
