/* The rules of Capture the Flag and Assault and the state of their flags and bombs, shared by
   src/ctf_assault.cpp, ctf_carrier_scoring.cpp, ctf_goal_lookup.cpp and ctf_touch_return.cpp. */

#ifndef GAME_ENGINE_MARKERS_H
#define GAME_ENGINE_MARKERS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "multiplayer_mode_classes.h"

/* An update copies the nine entries of carriers in groups of three. */
struct s_long_triple
{
	long a;
	long b;
	long c;
};

/* The state of a flag or bomb. is_planted and is_fully_charged are for bombs. The player of
   has_eligible_player_nearby is one who could take the item. */
struct s_slot_flags
{
	byte is_away_from_home : 1;
	byte is_planted : 1;
	byte has_eligible_player_nearby : 1;
	byte is_fully_charged : 1;
	byte unused : 4;
};

/* The flags or bombs of a match and the bases they belong to. The entries of a, b, c and bounds are the
   bases: a is the marker where the item starts, b and c are the markers of the two goals (NONE for none),
   and bounds has for each goal its radius (x) and how far it reaches down (y) and up (z). Item slots
   0 to 7 belong to teams and slot 8 is neutral. For each item, d counts seconds until return or detonation
   and times counts ticks left in the current second. An idle timer has d set to NONE.
   The nine shorts in unattended_ticks count ticks away from home with no carrier or eligible player nearby.
   Each entry in objects identifies the team's top scorer, or the overall top scorer for the neutral item.
   Each entry in carriers identifies the player who planted the bomb, or NONE.
   The entries in e track bomb charge in ticks, with NONE for no charge. Before the bomb is fully charged,
   the carrier loses three ticks of charge per tick outside the arming zone.
   player_times holds the tick each player must pass before another warning about a refused score or return.
   overtime_ticks is the extra time left at the end of a round. */
struct s_slot_table
{
	bool initialized;
	byte unknown01;
	short a[9];
	short b[9];
	short c[9];
	long neutral_spawn_marker_index;
	point3f bounds[2][9];
	short d[9];
	short times[9];
	byte unattended_ticks[0x14c - 0x138];
	long objects[9];
	union
	{
		byte flags[9];
		s_slot_flags flag_bits[9];
	};
	byte unknown179[3];
	union
	{
		s_long_triple triples[3];
		long carriers[9];
	};
	short e[9];
	byte unknown1b2[2];
	long player_times[16];
	long defending_team;
	byte unknown1f8[4];
	bool can_extend_round;
	byte unknown1fd[3];
	long overtime_ticks;
	word is_drop_event_suppressed;
	byte unknown206[2];
};

extern s_slot_table *g_ctf_objective_table;

/* The rules, of which g_ctf_assault_engine is the only object. In engine_peer.h, v22 through v50 occupy
   slots 0 through 28 and v0 through v20 occupy slots 30 through 50. */
class c_game_engine_markers : public c_game_engine
{
public:
	virtual long v22();
	virtual bool v23();
	virtual bool v26(long index);
	virtual void v28(long player_index);
	virtual void v34();
	virtual void v35(long player_index);
	virtual void v36(long local_player_index);
	virtual void v37(long player_index);
	virtual bool v38(long player_index, long object_index);
	virtual void v39(long player_index, long unit_index);
	virtual void v40();
	virtual real v41(long player_index);
	virtual long v42(long object_index);
	virtual void v43(long object_index);
	virtual void v45(long object_index, long unit_index);
	virtual void v46(long object_index, long unit_index);
	virtual long v47(long ticks, bool a, bool b);
	virtual long v48();
	virtual void v0(long killer, long victim, bool suicide, long);
	virtual long v1(long killer, long victim, bool suicide);
	virtual bool v3(long player_index, long query);
	virtual bool v4(long value);
	virtual bool v5(long player_index, long type);
	virtual void v6(long value);
	virtual long v7(long player_index, byte *flag);
	virtual long v9() { return 1; }
	virtual void v10();
	virtual void v14(long, s_stats *update);
	virtual void v15(dword *flags, long, long update);
	virtual bool v16(dword flags, long, long update);
};

#endif
