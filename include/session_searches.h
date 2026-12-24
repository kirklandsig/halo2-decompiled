/* SESSION_SEARCHES.H: the two searches of the session manager (g_session_searches, src/session_searches.cpp):
   each is a helper object (a vtable, then the fields of c_helper_a); the first is a c_helper_b, the
   second a c_helper_update. Bodies: src/online_session_and_ratings.cpp, and v5 in src/session_listing_description.cpp. */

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
	long session_age;
	long party_size_mask;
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
	bool ba;
	byte unknownb;
	long lc;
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

class c_helper_b : public c_helper_a
{
public:
	virtual void v3(s_helper_output *out);
	virtual long v4();
	virtual long v5(long size, void *data);
	virtual long v6();
	virtual bool v7();
};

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

#endif
