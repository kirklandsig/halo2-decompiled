#ifndef POSTGAME_STATISTICS_STORAGE_H
#define POSTGAME_STATISTICS_STORAGE_H

#include "ui_widget_base.h"

struct s_postgame_player
{
	s_postgame_player();
	word name[0x20];
	word team_name[0x10];
	long value60;
	long value64;
	long value68;
	long value6c;
	short value70;
	short value72;
	bool value74;
	byte unknown75[3];
	long value78;
	long medal_count;
	dword medals;
	long count;
	long value;
	long value2;
	/* the kills of each player */
	long values[0x10];
	dword valued0[4];
	word texte0[0x10];
	s_id_triplet id;
	long value10c;
	long value110;
};

struct s_postgame_team
{
	s_postgame_team();
	word name[0x20];
	word score[0x10];
	short unknown60;
	short color_index;
	word place[0x10];
};

typedef char assert_postgame_player_size[(sizeof(s_postgame_player) == 0x114) ? 1 : -1];
typedef char assert_postgame_team_size[(sizeof(s_postgame_team) == 0x84) ? 1 : -1];

extern s_postgame_player g_postgame_players[16];
extern s_postgame_team g_postgame_teams[16];

#endif
