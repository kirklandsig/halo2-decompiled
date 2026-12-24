/* Multiplayer modes share a set of rules and override the parts that govern their objectives,
   scoring and player markers. The game calls these methods through c_engine_peer in engine_peer.h.
   Most default handlers are in game_engine_defaults.cpp. The default speed and score column label
   are in game_engine_player_defaults.cpp. */

#ifndef MULTIPLAYER_MODE_CLASSES_H
#define MULTIPLAYER_MODE_CLASSES_H

#include "base_definitions.h"

struct s_engine_settings;
struct s_player_update;
struct s_stats;
struct s_replicated_player_state;

class c_game_engine
{
public:
	/* Each virtual table has 51 slots. Slots 0 through 28 are v22 through v50.
	   Slot 29 handles hits and does nothing by default. Slots 30 through 50 are v0 through v20.
	   In the original Slayer table, slot 0 is at 0x45c6d8 and v0 is at 0x45c750. */
	virtual long v22();
	virtual bool v23() { return false; }
	virtual void v24() {}
	virtual bool v25();
	virtual bool v26(long) { return true; }
	virtual void v27(long) {}
	virtual void v28(long) {}
	virtual void v29(long) {}
	virtual void v30(long) {}
	virtual void v31(long, long) {}
	virtual void v32(long) {}
	virtual void v33() {}
	virtual void v34() {}
	virtual void v35(long) {}
	virtual void v36(long) {}
	virtual void v37(long) {}
	virtual bool v38(long, long) { return true; }
	virtual void v39(long, long) {}
	virtual void v40() {}
	virtual real v41(long);
	virtual long v42(long);
	virtual void v43(long) {}
	virtual void v44(long) {}
	virtual void v45(long, long) {}
	virtual void v46(long, long) {}
	virtual long v47(long, bool, bool);
	virtual long v48() { return NONE; }
	virtual bool v49(short, short);
	virtual void v50(long);
	virtual void slot29(long, long, long) {}
	virtual void v0(long, long, bool, long) {}
	virtual long v1(long, long, bool);
	virtual void v2(long, long);
	virtual bool v3(long, long) { return true; }
	virtual bool v4(long) { return false; }
	virtual bool v5(long, long);
	virtual void v6(long);
	virtual long v7(long, byte *);
	virtual bool v8(long) { return false; }
	virtual long v9();
	virtual void v10();
	/* Each group of three methods initializes state, builds an update and applies it on a client.
	   The groups cover shared settings, the whole game mode and a single player, in that order. */
	virtual void v11(s_engine_settings *);
	virtual void v12(byte, dword *, s_engine_settings *);
	virtual bool v13(byte, s_engine_settings *);
	virtual void v14(long, s_stats *) {}
	virtual void v15(dword *, long, long) {}
	virtual bool v16(dword, long, long) { return false; }
	virtual void v17(long, long, real *);
	virtual void v18(short, dword *, long, s_replicated_player_state *);
	virtual bool v19(short, dword, long, s_player_update *);
	virtual long v20(long, long, long, long, long);
};

/* Slayer and Oddball use slots 44 through 46 in game_engine_shared_updates.cpp to send
   just the five shared groups of settings. */
class c_game_engine_shared_updates : public c_game_engine
{
public:
	virtual void v14(long, s_stats *);
	virtual void v15(dword *, long, long);
	virtual bool v16(dword, long, long);
};

/* Slayer tracks player targets in slayer_player_targets.cpp and scores kills in game_engine_defaults.cpp.
   Slot 14 draws teammate markers in game_engine_teammate_markers.cpp. */
class c_kill_scoring_engine : public c_game_engine_shared_updates
{
public:
	virtual long v22() { return 2; }
	virtual bool v23();
	virtual void v27(long);
	virtual void v28(long);
	virtual void v31(long, long);
	virtual void v36(long);
	virtual void v0(long, long, bool, long);
	virtual bool v4(long);
};

/* Oddball and King of the Hill share the score column label supplied by slot 28. */
class c_oddball_hill_engine_base : public c_game_engine_shared_updates
{
public:
	virtual void v50(long);
};

/* Oddball scores possession in team_ball_scoring.cpp. In its original table at 0x45c7a8,
   slots 1, 6, 14, 15, 18, 19, 23, 24 and 28 use handlers in game_engine_defaults.cpp. */
class c_ball_possession_engine : public c_oddball_hill_engine_base
{
public:
	virtual long v9() { return 2; }
	virtual bool v23();
	virtual void v28(long);
	virtual void v36(long);
	virtual void v37(long);
	virtual void v40();
	virtual real v41(long);
	virtual void v45(long, long);
	virtual void v46(long, long);
	virtual void v0(long, long, bool, long);
	virtual void v2(long, long);
	virtual bool v5(long, long);
	virtual long v7(long, byte *);
};

/* King of the Hill tracks the active hill and its occupants in hill_game_engine.cpp.
   In its original table at 0x45c878, slots 30, 32, 35 and 44 through 46 use hill_and_territories.cpp.
   That file also defines the separate Territories engine whose table starts at 0x45c948. */
class c_hill_game_engine : public c_oddball_hill_engine_base
{
public:
	virtual long v22() { return 0; }
	virtual long v9() { return 3; }
	virtual bool v23();
	virtual bool v25();
	virtual void v28(long);
	virtual void v35(long);
	virtual void v36(long);
	virtual void v40();
	virtual void v37(long);
	virtual void v0(long, long, bool, long);
	virtual void v2(long, long);
	virtual bool v5(long, long);
	virtual void v14(long, s_stats *);
	virtual void v15(dword *, long, long);
	virtual bool v16(dword, long, long);
};

#endif
