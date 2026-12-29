/* The memory stages, by the kind of game, and the subsystems that share a heap in each of them. */

#ifndef GAME_MEMORY_STAGE_CALLBACKS_H
#define GAME_MEMORY_STAGE_CALLBACKS_H

/* A memory stage is a division of the heap among the subsystems. Only one stage is in use at a time.
   The shared stage serves multiplayer, the menus and distributed campaigns (network games where
   the host decides and other machines predict). Other campaigns have stages of their own, chosen by
   cooperative play and whether the player is signed in online. */
enum e_game_memory_stage
{
	_game_memory_stage_none,
	_game_memory_stage_shared,
	_game_memory_stage_online_campaign,
	_game_memory_stage_online_cooperative_campaign,
	_game_memory_stage_campaign,
	_game_memory_stage_cooperative_campaign
};

enum { k_game_memory_stage_callback_count = 8 };

struct s_callback_pair;

/* A stage change calls each disposal routine before freeing the heap and initializes each subsystem
   after allocating the new heap. Both passes follow table order. */
extern s_callback_pair g_game_memory_stage_callback_table[k_game_memory_stage_callback_count];

#endif
