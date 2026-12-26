/* The session manager advertises matches to other parties and the party itself to the session browser.
   Both listings track online tasks, publish available places and answer probes from other machines. */

#ifndef SESSION_LISTINGS_H
#define SESSION_LISTINGS_H

#include "base_definitions.h"
#include "session_search_results.h"

class c_network_game_session;
class c_session_state_matchmaking;

struct s_session_owner;

/* The party listing reads the host's network and player limits from c_network_game_session. */
struct s_listing_session_view
{
	byte unknown00[0x18];
	long network_type; /* e_network_session_type */
	byte unknown1c[0x1118 - 0x1c];
	long player_count;
	byte unknown111c[0x4994 - 0x111c];
	long max_player_count;
	byte unknown4998[0x741c - 0x4998];
	long state; /* e_network_session_state */
};

/* The listing reads party_session through s_listing_session_view. s_session_owner_view
   in party_and_match_sessions.h uses the full session type for all three sessions. */
struct s_listing_owner_view
{
	long state;                          /* an e_session_manager_state */
	byte unknown04[0x2c];
	s_listing_session_view *party_session;
	long joining_session;                /* Address of the session the party is joining. */
	c_network_game_session *match_session;
};

/* The session manager keeps one listing per advertised session. Task indices are NONE while idle.
   All four times use the network clock in milliseconds. Zero allows an immediate first attempt. */
class c_session_listing
{
public:
	/* Begin with no listing. owner points to the session owner and key_index selects the transport key. */
	virtual void initialize(long owner, long key_index);

	/* Close creation and update tasks, leaving a pending deletion alone. */
	virtual void close_tasks();

	/* Follow online tasks, publish changes and refresh the reply to probes from other machines. */
	virtual void update();

	/* The party puts its free places in available_slot_count and leaves the public and private counts zero.
	   Bit zero of party_size_mask admits one player, bit one admits two, and so on. */
	virtual void fill_properties(s_session_listing_properties *out);

	/* Minimum milliseconds between changes to the listed properties. The first update and changes
	   to the party size mask or either level limit bypass the wait. */
	virtual long get_update_interval();

	/* Return the bytes written, rounded up, or zero to omit the description. */
	virtual long write_probe_reply(long buffer_size, void *buffer) { return 0; }

	/* Probe reply bandwidth in bits per second. The party uses a separate rate during play. */
	virtual long get_probe_bandwidth();

	/* A signed-in host can list a party once the manager has a session, unless the game is offline. */
	virtual bool should_advertise();

	s_listing_owner_view *source;
	bool is_initialized;
	bool is_online;                    /* The online logon is connected. */
	bool is_active;                    /* This machine has registered the listing's key with the transport. */
	byte unknownb;
	long create_task_index;
	long last_create_time;
	long update_task_index;
	long properties_sent_ticks;        /* Time of the last attempt to update the properties. */
	long delete_task_index;
	long last_delete_time;
	bool listening;
	byte unknown25[3];
	long listen_time;                  /* Last refresh of the probe reply. */
	long security_key_index;             /* an e_session_key_index */
	bool has_remote_listing;           /* May outlast local activity until deletion completes. */
	byte unknown31[3];
	s_online_match_session_info info;
};

/* The match listing includes the hopper and player levels while the host gathers players. */
class c_match_listing : public c_session_listing
{
public:
	virtual void fill_properties(s_session_listing_properties *out);
	virtual long get_update_interval();
	virtual long write_probe_reply(long buffer_size, void *buffer);
	virtual long get_probe_bandwidth();

	/* Advertise while gathering online if this machine hosts both sessions and the match's
	   maximum player count fits the playlist's capacity. */
	virtual bool should_advertise();
};

/* The party listing sends the browser description and copies the listing ID back to the party. */
class c_party_listing : public c_session_listing
{
public:
	virtual void update();
	virtual long write_probe_reply(long buffer_size, void *buffer);
	virtual void initialize_party_listing(long owner);
};

/* Both listings share the session owner. The manager saves the matchmaking state pointer here,
   but the match listing checks the owner's mode and the two sessions to decide when to advertise. */
struct s_session_listings
{
	bool initialized;
	c_match_listing match_listing;
	c_session_state_matchmaking *matchmaking;
	c_party_listing party_listing;
};

extern s_session_listings g_session_listings;

/* Assign separate transport keys to the match and party listings. */
void __fastcall session_listings_initialize(s_session_owner *owner, c_session_state_matchmaking *matchmaking);

/* Close both listings' creation and update tasks. Pending deletions continue. */
void __fastcall session_listings_dispose(void);

#endif
