/* The multiplayer game engines as their callers see them: the objects in g_game_engine_table, by the engine
   index of g_multiplayer_match_state. The engines themselves are the classes of multiplayer_mode_classes.h,
   which have the same 51 virtual functions in the same order; the bodies here are never called. */

#ifndef ENGINE_PEER_H
#define ENGINE_PEER_H

#include "base_definitions.h"

struct s_stats;
struct s_event;

class c_engine_peer
{
public:
	virtual long p0() { return 0; } /* the number of the game type */
	virtual bool p1() { return false; } /* sets up the engine for a map; false leaves the game without one */
	virtual void p2() {} /* the map ends */
	virtual void p3() {} /* a round is prepared */
	virtual bool p4(long) { return false; } /* whether the engine can use a team on this map */
	virtual void p5(long) {} /* a player joined */
	virtual void p6(long) {} /* a player's machine became ready */
	virtual void p7(long) {} /* a player left */
	virtual void p8(long) {} /* a player came back */
	virtual void p9(long, long) {} /* a player moved to another player index: the old and the new one */
	virtual void p10(long) {} /* a player changed team */
	virtual void p11() {}
	virtual void p12() {} /* the game starts; its simulation entities exist */
	virtual void p13(long) {} /* draws the engine's things in the world for a local player */
	virtual void p14(long) {} /* draws the engine's marks on the HUD of a player */
	virtual void p15(long) {} /* the update of one player in each tick */
	virtual void p16() {}
	virtual void p17(long, long) {} /* a player is at an objective item: the player and the item */
	virtual void p18() {} /* the update of the engine in each tick, after the players */
	virtual real p19(long) { return 0.0f; } /* the speed factor of a player, 1 for the normal speed */
	virtual void p20() {}
	virtual void p21(long) {} /* an objective item was registered */
	virtual void p22(long) {} /* an objective item is taken off the list */
	virtual void p23(long, long) {} /* an objective item was picked up: the item and the unit */
	virtual void p24(long, long) {} /* an objective item was dropped: the item and the unit */
	/* the ticks left in the round, which the engine may change (game_engine_round_ticks_remaining) */
	virtual long p25(long time_left, bool flag, bool unknown) { return 0; }
	virtual long p26() { return 0; } /* the team that gets the first team designator, or NONE */
	virtual bool p27(short, short) { return false; } /* whether two teams are enemies */
	virtual void p28() {}
	virtual void p29(long, long, bool) {} /* a player was hit: the attacker and the player */
	virtual void p30(long, long, bool, long) {} /* a player was killed: killer, victim, whether a betrayal */
	virtual long p31(long, long, bool) { return 0; } /* the event to announce for a kill, or NONE */
	virtual void p32() {}
	virtual void p33() {}
	virtual void p34() {}
	/* whether the rules give a player a bonus: 1 camouflage, 2 more damage, 3 less damage taken */
	virtual bool p35(long, long) { return false; }
	virtual void p36(long) {} /* the round changes to a new state */
	virtual long p37(long, bool *) { return 0; } /* the engine's status message for a player, or NONE */
	virtual bool p38(long) { return false; } /* whether an objective item that lies around may be deleted */
	virtual long get_current_id() { return 0; } /* the type of the engine's simulation entity, or NONE */
	virtual void p40() {} /* this machine takes over the game */
	/* p41 to p43 set the replicated state that all engines share to its first values, copy what changed into
	   an update and take an update over on a client. p44 to p46 do so for the whole state of the game, p47 to
	   p49 for that of one player; the entity definitions call these. */
	virtual void p41(s_stats *) {}
	virtual long p42(long, long *, long) { return 0; }
	virtual byte p43(long, long) { return 0; }
	virtual long p44(long, long) { return 0; }
	virtual long p45(long, long, long) { return 0; }
	virtual bool p46(long, long, long) { return false; }
	virtual void p47(long, long, long) {}
	virtual void p48(long, long, long, long) {}
	virtual bool p49(long, long, long, long) { return false; }
	/* writes the text for a token in the message of an event, if the engine knows the token; returns its
	   length or 0 (game_engine_event_responses.cpp) */
	virtual long get_event_token_text(word const *, long, s_event *, word *, long) { return 0; }
};

#endif
