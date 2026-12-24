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
	long l18;
	byte unknown1c[0x1118 - 0x1c];
	long l1118;
	byte unknown111c[0x4994 - 0x111c];
	long l4994;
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
	long l0;
	long l4;
	long l8;
	long lc;
	long l10;
	long l14;
	long l18;
	long l1c;
	long l20;
	long l24;
	long l28;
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
	bool b8;
	bool b9;
	bool ba;
	byte unknownb;
	long lc;
	long l10;
	long l14;
	long l18;
	long l1c;
	long l20;
	bool listening;
	byte unknown25[3];
	long listen_time;
	long l2c;
	bool b30;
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
