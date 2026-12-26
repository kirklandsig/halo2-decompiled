/* The local player's score and rival, clock and objectives on the HUD. */

#ifndef PLAYER_SCORE_DISPLAY_H
#define PLAYER_SCORE_DISPLAY_H

#include "game_engine_shared_rules.h"
#include "game_variant_validation.h"

enum { k_zone_capacity = 8 };

/* The score or number of rounds needed to fill the HUD bar is its limit. */
struct s_player_score_display
{
	long type;
	bool teams;
	byte unknown05[3];
	long limit;
	word name[k_variant_name_capacity];
	bool timer;
	byte unknown4d;
	word timer_text[k_scoreboard_number_capacity];
	byte unknown5e[2];
	color3f color;
	bool leading;
	byte unknown6d[3];
	long player_index;
	long score;
	word score_text[k_scoreboard_number_capacity];
	bool rival;
	byte unknown89[3];
	long rival_index;
	color3f rival_color;
	long rival_score;
	word rival_text[k_scoreboard_number_capacity];
	bool charge;
	byte unknownb1[3];
	real charge_fraction;
	long zone_count;
	dword zone_colors[k_zone_capacity];
	real zone_progress[k_zone_capacity];
};
CHECK_SIZE(s_player_score_display, 0xfc);

#endif
