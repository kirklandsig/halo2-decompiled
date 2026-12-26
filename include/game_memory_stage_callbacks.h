/* The memory stages, by the kind of game, and the subsystems that share a heap in each of them. */

#ifndef GAME_MEMORY_STAGE_CALLBACKS_H
#define GAME_MEMORY_STAGE_CALLBACKS_H

/* The memory stages (game_memory_select_stage). The first is for everything but a campaign on this machine
   alone. The others are for such a campaign, by whether the user is connected to the online service. */
enum e_game_memory_stage
{
	_game_memory_stage_none,
	_game_memory_stage_shared,
	_game_memory_stage_online_campaign,
	_game_memory_stage_online_cooperative_campaign,
	_game_memory_stage_campaign,
	_game_memory_stage_cooperative_campaign
};

struct s_callback_pair;

extern s_callback_pair g_game_memory_stage_callback_table[8];

#endif
