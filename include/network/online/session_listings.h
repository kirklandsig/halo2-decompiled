/* The session manager advertises matches to other parties and the party itself to the session browser.
   Both listings track online tasks and publish available places. Other machines send probes to measure
   the quality of the connection. The host can include a session description in its reply. */

#ifndef SESSION_LISTINGS_H
#define SESSION_LISTINGS_H

#include "base_definitions.h"
#include "session_search_results.h"

class c_network_game_session;
class c_session_state_matchmaking;

struct s_session_owner;
struct s_session_owner_view;

/* The session manager keeps one listing per advertised session. The methods here describe the party
   unless c_match_listing or c_party_listing overrides them. Task indices are NONE while idle.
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

	/* Fills out with the properties that other machines can search for. The party gives only its free places,
	   in available_slot_count, and the party sizes that fit. The match adds its public slot counts, playlist,
	   age in seconds and three player levels: the average, adjusted minimum and maximum.
	   The playlist raises the minimum if needed to the lowest level that can play with the maximum.
	   Bit zero of party_size_mask admits one player, bit one admits two, and so on. */
	virtual void fill_properties(s_session_listing_properties *out);

	/* Returns the minimum wait in milliseconds between attempts to update the listed properties.
	   The first update and changes to the party size mask or either level limit bypass the wait. */
	virtual long get_update_interval();

	/* Writes the session's description into buffer for the reply to a probe. Returns its size in bytes, counting a
	   partial last byte as a whole one. Returns zero if there is no description or it does not fit. The reply then
	   omits the description. */
	virtual long write_probe_reply(long buffer_size, void *buffer) { return 0; }

	/* Returns the bandwidth in bits per second for replies to probes from other machines.
	   The party uses a separate rate during play. */
	virtual long get_probe_bandwidth();

	/* Returns true when this machine is signed in, the manager has a session and this machine
	   hosts a party whose network type is not offline. */
	virtual bool should_advertise();

	s_session_owner_view *source;      /* The session manager's state and its three sessions. */
	bool is_initialized;
	bool is_online;                    /* The online logon is connected. */
	bool is_active;                    /* This machine has registered the listing's key with the transport. */
	byte unknownb;
	long create_task_index;
	long last_create_time;
	long update_task_index;
	long last_update_time;        /* Time of the last attempt to update the properties. */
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

/* The match listing advertises the match while the host gathers players. It gives the average,
   adjusted minimum and maximum player levels. It also gives the index of the hopper, as the code
   calls a matchmaking playlist. */
class c_match_listing : public c_session_listing
{
public:
	virtual void fill_properties(s_session_listing_properties *out);
	virtual long get_update_interval();
	virtual long write_probe_reply(long buffer_size, void *buffer);
	virtual long get_probe_bandwidth();

	/* Returns true when this machine is online and hosts both sessions, the party is gathering
	   players in matchmaking, and the selected playlist exists and can hold the match's
	   maximum player count. */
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

/* Sets up the match and party listings for this session owner, with nothing listed yet.
   Each listing gets its own transport key. */
void __fastcall session_listings_initialize(s_session_owner *owner, c_session_state_matchmaking *matchmaking);

/* Close both listings' creation and update tasks. Pending deletions continue. */
void __fastcall session_listings_dispose(void);

#endif
