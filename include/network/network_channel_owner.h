/* The network observer keeps one channel to each remote machine. The sessions and the simulation's watcher
   share these channels as their owners. The observer asks owners about trust until one trusts the channel.
   It asks each owner whether it may retry a connection. It also tells the owner when a connection changes
   or a channel closes. */

#ifndef NETWORK_CHANNEL_OWNER_H
#define NETWORK_CHANNEL_OWNER_H

#include "base_definitions.h"

/* The calls that the observer makes on an owner of channels. A session owns the observer channels for its
   members. It leaves channel_closed empty. The simulation's c_lifecycle_watcher repeats these functions in
   the same order. */
class c_network_channel_owner
{
public:
	/* accepts_channel returns true if the observer should send a packet to keep an idle
	   channel open. channel_is_trusted returns true if the channel qualifies for a target
	   packet rate and extra traffic during a bandwidth probe.
	   A live session uses the same rule for both tests. A peer accepts only the host's
	   channel. The host accepts any member's channel. The simulation's lifecycle watcher
	   accepts every channel it owns. */
	virtual bool accepts_channel(long channel_index) { return false; }
	virtual bool channel_is_trusted(long channel_index) { return false; }

	/* Return true if the observer may retry the connection to this member.
	   A channel without a member cannot retry. The observer sets was_connected when reconnecting
	   a previously connected channel. This lets the host retry a machine with no players.
	   A peer that has begun leaving still refuses the retry. */
	virtual bool channel_may_retry_connection(long channel_index, bool was_connected) { return false; }

	/* channel_connection_changed tells the owner that a channel's connection opens or ends. local_sequence is
	   the sequence number of that connection. channel_closed tells the owner that the observer has closed the
	   channel. The observer can still retry it later.
	   A peer announces itself when its connection to the host opens. On disconnect the host forgets
	   the versions sent to that peer so it can send full updates when the peer returns. */
	virtual void channel_connection_changed(long channel_index, long local_sequence, bool connected) {}
	virtual void channel_closed(long channel_index) {}

	/* Return the member slot for this channel, or NONE if it has no slot.
	   A channel can have a member slot before the roster arrives. */
	virtual long find_member_by_channel(long channel_index) { return NONE; }
};

#endif
