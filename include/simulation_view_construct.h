/* Prepares the memory of a simulation view, which stands for one remote machine of a network game. */

#ifndef SIMULATION_VIEW_CONSTRUCT_H
#define SIMULATION_VIEW_CONSTRUCT_H

struct s_simulation_view_initial_fields;

/* Clears the connection callback and its message handlers, except for the callback's active flag, which stays
   as it was. Marks the view unestablished and zeros the join queue's capacity and data pointer. */
void __fastcall simulation_view_construct(s_simulation_view_initial_fields *fields);

#endif
