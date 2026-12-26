/* Prepares the memory of a simulation view, which stands for one remote machine of a network game. */

#ifndef SIMULATION_VIEW_CONSTRUCT_H
#define SIMULATION_VIEW_CONSTRUCT_H

struct s_simulation_view_initial_fields;

/* Clears callbacks, message handlers and the join queue and marks the new view as unestablished. */
void __fastcall simulation_view_construct(s_simulation_view_initial_fields *fields);

#endif
