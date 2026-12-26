/* The session manager advertises matches to other parties and the party itself to the session browser.
   Both listings track online tasks, publish available places and answer probes from other machines. */

#ifndef SESSION_LISTINGS_H
#define SESSION_LISTINGS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

class c_network_game_session;
class c_session_state_matchmaking;

struct s_listing_session_view
{
	byte unknown00[0x18];
	long network_type;
	byte unknown1c[0x1118 - 0x1c];
	long player_count;
	byte unknown111c[0x4994 - 0x111c];
	long max_player_count;
	byte unknown4998[0x741c - 0x4998];
	long state;
};

/* The listing reads the party through party_session and the match through match_session in the same session owner. */
struct s_listing_owner_view
{
	long mode;                           /* an e_session_manager_state */
	byte unknown04[0x2c];
	s_listing_session_view *party_session;
	long unknown34;
	c_network_game_session *match_session;
};

#include "session_search_results.h"

class c_session_listing
{
public:
	virtual void initialize(long owner, long key_index);
	virtual void close_tasks();
	virtual void update();
	virtual void fill_properties(s_session_listing_properties *out);
	virtual long get_update_interval();
	virtual long write_probe_reply(long size, void *data) { return 0; }
	virtual long get_probe_bandwidth();
	virtual bool should_advertise();

	s_listing_owner_view *source;
	bool is_initialized;
	bool is_online;
	bool is_active;                    /* The listing is active on this machine. */
	byte unknownb;
	long create_task_index;                    /* This task creates the online listing. */
	long last_create_time;
	long update_task_index;
	long properties_sent_ticks;
	long delete_task_index;
	long last_delete_time;
	bool listening;
	byte unknown25[3];
	long listen_time;
	long security_key_index;             /* an e_session_key_index */
	bool has_remote_listing;
	byte unknown31[3];
	s_online_match_session_info info;
};

/* The match listing includes the hopper and player levels while the host gathers players. */
class c_match_listing : public c_session_listing
{
public:
	virtual void fill_properties(s_session_listing_properties *out);
	virtual long get_update_interval();
	virtual long write_probe_reply(long size, void *data);
	virtual long get_probe_bandwidth();
	virtual bool should_advertise();
};

/* The party listing sends the browser description and copies the listing ID back to the party. */
class c_party_listing : public c_session_listing
{
public:
	virtual void update();
	virtual long write_probe_reply(long size, void *data);
	virtual void initialize_party_listing(long owner);
};

struct s_session_listings
{
	bool initialized;
	c_match_listing match_listing;
	c_session_state_matchmaking *matchmaking;
	c_party_listing party_listing;
};

extern s_session_listings g_session_listings;

struct s_session_owner;

void __fastcall session_listings_initialize(s_session_owner *owner, c_session_state_matchmaking *matchmaking);
void __fastcall session_listings_dispose(void);

#endif
