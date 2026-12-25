/* The session manager advertises matches to other parties and the party itself to the session browser.
   Both listings track online tasks, publish available places and answer probes from other machines. */

#ifndef SESSION_SEARCHES_H
#define SESSION_SEARCHES_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

class c_network_game_session;
class c_session_state_matchmaking;

struct s_helper_game
{
	byte unknown00[0x18];
	long network_type;
	byte unknown1c[0x1118 - 0x1c];
	long player_count;
	byte unknown111c[0x4994 - 0x111c];
	long max_player_count;
	byte unknown4998[0x741c - 0x4998];
	long mode;
};

/* The listing reads the party through game and the match through other_game in the same session owner. */
struct s_helper_source
{
	long type;
	byte unknown04[0x2c];
	s_helper_game *game;
	long unknown34;
	c_network_game_session *other_game;
};

struct s_helper_output
{
	long public_filled_count;
	long public_open_count;
	long private_filled_count;
	long lc;
	long playlist_slot;
	long average_level;
	long available_slot_count;
	long adjusted_minimum_level;
	long maximum_level;
	long session_age;           /* The host reports the age of the match in seconds. */
	long party_size_mask;       /* Bit zero admits one player, bit one admits two and so on. */
};

struct s_online_match_session_info
{
	XNKEY key;
	XNKID session_id;
	XNADDR address;
	s_helper_output output;
};

class c_helper_a
{
public:
	/* v0 sets up the listing. v1 closes creation and update tasks. v2 keeps the listing in sync.
	   v3 fills the advertised properties and v4 gives the update interval in milliseconds.
	   v5 writes a probe reply, v6 gives its bandwidth and v7 decides whether to advertise. */
	virtual void v0(long a, long b);
	virtual void v1();
	virtual void v2();
	virtual void v3(s_helper_output *out);
	virtual long v4();
	virtual long v5(long size, void *data) { return 0; }
	virtual long v6();
	virtual bool v7();

	s_helper_source *source;
	bool is_initialized;
	bool is_online;
	bool ba;                    /* The listing is active on this machine. */
	byte unknownb;
	long lc;                    /* This task creates the online listing. */
	long last_create_time;
	long update_task_index;
	long properties_sent_ticks;
	long delete_task_index;
	long last_delete_time;
	bool listening;
	byte unknown25[3];
	long listen_time;
	long security_key_index;
	bool has_remote_listing;
	byte unknown31[3];
	s_online_match_session_info info;
};

/* The match listing includes the hopper and player levels while the host gathers players. */
class c_helper_b : public c_helper_a
{
public:
	virtual void v3(s_helper_output *out);
	virtual long v4();
	virtual long v5(long size, void *data);
	virtual long v6();
	virtual bool v7();
};

/* The party listing sends the browser description and copies the listing ID back to the party. */
class c_helper_update : public c_helper_a
{
public:
	virtual void v2();
	virtual long v5(long size, void *data);
	virtual void v8(long a);
};

struct s_session_searches
{
	bool initialized;
	c_helper_b search_a;
	c_session_state_matchmaking *matchmaking;
	c_helper_update search_b;
};

extern s_session_searches g_session_searches;

struct s_session_owner;

void __fastcall session_searches_initialize(s_session_owner *owner, c_session_state_matchmaking *matchmaking);
void __fastcall session_searches_dispose(void);

#endif
