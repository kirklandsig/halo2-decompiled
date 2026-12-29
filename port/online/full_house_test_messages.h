/* port: which kinds of the game's messages went between the copies, in the full
   house. Start at messages_are_counted, which installs the counters. Follow
   estimate_bits for announcements on the host and apply for those received
   by clients. full_house_test.cpp and full_house_plans_test.cpp include this file.

   What a machine tells the others at once, and not as the state of an object, is
   an event: a shot, a hit, a door's switch, a boarded vehicle, a wish to leave a
   seat. The game has 26 kinds of them (e_simulation_event), each with a
   definition that writes it into a datagram and does what one that came says. In
   front of each definition stands one of the test's own here, which counts and
   hands on.

   DIR/NAME-messages has a line for each kind: its number, how often this copy
   wrote one for another machine, and how often it called apply for one that came, in
   all games of the run. The script tells which kinds no copy had from another: the
   run did not test them.

   One kind is what the announcer says and what the screen writes: who killed whom,
   a flag taken, a new leader (s_event, game_engine_events.h). The host queues each
   for clients with an established view and an event channel. A client must confirm
   every player the message names before it expires to receive it. Every copy finds
   the words for its own players in it. DIR/NAME-words
   has a line for each in this play: the clock that all copies share, and the nine
   numbers of the record (the last is the territory, which goes over the network in
   that kind of game alone). The last line has the clocks when the copy began to look
   and when it stopped. During the comparison period each client must receive
   each host announcement once and have no extra announcements. The script
   allows unmatched announcements near the start and end of play. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_MESSAGES_H
#define PORT_ONLINE_FULL_HOUSE_TEST_MESSAGES_H

#include "game_engine_events.h"
#include "network_configuration_records.h"
#include "simulation_event_dispatch_and_controls.h"
#include "simulation_types.h"
#include "simulation_world_entities.h"

enum
{
	WORDS = 4000,	/* maximum announcements per play */
	WORDS_BYTES_PER_LINE = 80,
	MESSAGES_BYTES_PER_LINE = 40
};
static struct
{
	unsigned int clock;
	const void *data;	/* on the host: where the message lies in its queue, */
	long started;		/* and when it was put there */
	s_event event;
} words[WORDS];
static long word_count;
static unsigned int words_from;		/* the clock when the list began */

static void word_note(const s_event *event, const void *data, long started)
{
	if (word_count >= WORDS)
		return;
	auto &note = words[word_count];
	note.clock = port_link_test_shared_milliseconds();
	note.data = data;
	note.started = started;
	note.event = *event;
	word_count++;
}

/* Records an announcement once on the host when the game first estimates its size.
   Each estimate for an eligible client calls this. The game can estimate the
   same message again or let it expire.
   The data address and start time together identify the message. */
static void note_queued_announcement(const s_replication_event_node *message)
{
	for (long i = word_count - 1; i >= 0; i--)
		if (words[i].data == message->data && words[i].started == message->time)
			return;
	word_note((const s_event *)message->data, message->data, message->time);
}

class c_counted_event : public c_simulation_event_definition
{
public:
	c_simulation_event_definition *own;	/* the game's */
	long kind;		/* e_simulation_event */
	long sent;
	long came;

	virtual long event_type() { return own->event_type(); }
	virtual void event_name_slot() { own->event_name_slot(); }
	virtual long payload_size() { return own->payload_size(); }
	virtual long entity_count() { return own->entity_count(); }
	virtual bool allows_pending_deletion() { return own->allows_pending_deletion(); }
	virtual bool applies_to_recipient(s_simulation_event_header *event, s_replication_observer_set *observers)
	{
		return own->applies_to_recipient(event, observers);
	}
	virtual void estimate_bits(s_simulation_event_header *event, s_replication_observer_set *observers, long *estimated_bits)
	{
		if (kind == _simulation_event_game_engine)
			note_queued_announcement((const s_replication_event_node *)event);
		own->estimate_bits(event, observers, estimated_bits);
	}
	virtual real relevance(s_simulation_event_header *event, s_replication_observer_set *observers, long maximum_distance_bits)
	{
		return own->relevance(event, observers, maximum_distance_bits);
	}
	virtual void describe(s_simulation_event_header *event, long observers, long maximum_distance_bits, long buffer_size, long buffer)
	{
		own->describe(event, observers, maximum_distance_bits, buffer_size, buffer);
	}
	virtual void encode(long data_size, long payload, long stream)
	{
		sent++;
		own->encode(data_size, payload, stream);
	}
	virtual bool decode(long data_size, void *payload, void *stream) { return own->decode(data_size, payload, stream); }
	virtual void apply(long entities, long references, long data_size, void *payload)
	{
		came++;
		if (kind == _simulation_event_game_engine)
			word_note((const s_event *)payload, NULL, 0);
		own->apply(entities, references, data_size, payload);
	}
};
static c_counted_event counted_events[number_of_simulation_events];

/* puts a counting definition in front of each of the game's: once, after the
   game's start-up has filled its table of them */
static void messages_are_counted(void)
{
	s_simulation_event_definitions *table = (s_simulation_event_definitions *)g_simulation_definition_registry;
	check(table && table->count == number_of_simulation_events, "the game has its 26 kinds of messages");
	for (long i = 0; table && i < table->count && i < number_of_simulation_events; i++)
	{
		counted_events[i].own = table->definitions[i];
		counted_events[i].kind = i;
		table->definitions[i] = &counted_events[i];
	}
}

static void words_anew(void)
{
	word_count = 0;
	words_from = port_link_test_shared_milliseconds();
}

static void words_end(const char *directory)
{
	static char text[(WORDS + 1) * WORDS_BYTES_PER_LINE];
	char file[1024];
	int at = 0;
	for (long i = 0; i < word_count; i++)
	{
		const s_event &event = words[i].event;
		at += sprintf(text + at, "%u %ld %ld %ld %ld %ld %ld %ld %ld %d\n", words[i].clock, event.type, event.subtype, event.recipient_player_index,
			event.cause_player_index, event.cause_team, event.effect_player_index, event.effect_team, event.display_count,
			event.type == _game_event_group_territories ? event.territory_index : 0);
	}
	at += sprintf(text + at, "%u %u\n", words_from, port_link_test_shared_milliseconds());
	path(file, directory, house_file("words"));
	check(word_count < WORDS && port_link_test_write(file, text, at) == 0, "and what the announcer had to say");
}

/* writes how often each kind of message went; after each play, so the last
   one's file has them all */
static void messages_end(const char *directory)
{
	char text[number_of_simulation_events * MESSAGES_BYTES_PER_LINE], file[1024];
	int at = 0;
	for (long i = 0; i < number_of_simulation_events; i++)
		at += sprintf(text + at, "%ld %ld %ld\n", i, counted_events[i].sent, counted_events[i].came);
	path(file, directory, client_file("messages"));
	check(port_link_test_write(file, text, at) == 0, "and which messages went");
}

#endif
