/* The records behind the spoken lines and cries of a unit. s_dialogue_definition_sounds is the dialogue tag, which
   holds the sounds of one voice. s_unit_dialogue_request is a line to speak and s_unit_dialogue_state what a unit is
   saying now. A line reserves the unit's voice from its start through the pause after it. The vocalization queue (lines
   that wait for their turn) and damage reactions can interrupt it. */

#ifndef UNIT_DIALOGUE_STATE_H
#define UNIT_DIALOGUE_STATE_H

#include "base_definitions.h"
#include "ai_dialogue_requests.h"
#include "sound_permutation_choice.h"
#include "layout_checks.h"

/* One line of a dialogue tag. The index of the entry says what the line is about. */
struct s_dialogue_definition_entry
{
	byte unknown00[0xc];
	long sound_tag_index;
};
CHECK_SIZE(s_dialogue_definition_entry, 0x10);
CHECK_OFFSET(s_dialogue_definition_entry, sound_tag_index, 0xc);

/* A dialogue tag, the voice of one kind of speaker. */
struct s_dialogue_definition_sounds
{
	byte unknown00[0xc];
	long entry_count;
	s_dialogue_definition_entry *entries;
	long dialogue_name;
};
CHECK_OFFSET(s_dialogue_definition_sounds, entry_count, 0xc);
CHECK_OFFSET(s_dialogue_definition_sounds, entries, 0x10);
CHECK_OFFSET(s_dialogue_definition_sounds, dialogue_name, 0x14);

/* The target of a spoken line and the details of the event reported to listeners. */
struct s_vocalization_context
{
	short rule_group_index; /* NONE without a dialogue rule */
	byte unknown02[0x2];
	long target_index; /* NONE without a target */
	s_ai_event_payload listener_event;
};
CHECK_SIZE(s_vocalization_context, 0x1c);
CHECK_OFFSET(s_vocalization_context, rule_group_index, 0x0);
CHECK_OFFSET(s_vocalization_context, target_index, 0x4);
CHECK_OFFSET(s_vocalization_context, listener_event, 0x8);

/* Priorities with a rule of their own, as s_unit_dialogue_request explains. */
enum
{
	k_first_protected_line_priority = 10,
	k_wait_for_notification_priority = 12,
	k_immediate_dialogue_priority = 13, /* from here on a line goes to the unit without waiting in the queue */
	k_last_tie_interrupt_priority = 14,
	k_dead_speaker_priority = 15
};

/* A line for a unit to speak. unit_dialogue_start copies it over the current line without comparing priorities.
   unit_dialogue_can_start and the vocalization queue make that comparison first, but a sound that a unit
   adopts skips it. Higher priority wins. Priorities 13 and 14 also win ties. A pain cry (12) can interrupt
   a line of priority 10 or 11 only after the game notifies listeners of that line. Only 15 can speak
   after death. */
struct s_unit_dialogue_request
{
	short priority;
	union
	{
		short entry_index; /* NONE when adopting a sound already playing */
		word entry_word;
	};
	long sound_tag_index; /* NONE for a silent line */
	short notification_delay_ticks;
	short post_playback_delay_ticks;
	union
	{
		s_sound_permutation_choice permutation;
		short permutation_word;
	};
	byte unknown0e[0x2];
	long record_index; /* vocalization queue record, NONE for an unqueued line */
	s_vocalization_context context;
};
CHECK_SIZE(s_unit_dialogue_request, 0x30);
CHECK_OFFSET(s_unit_dialogue_request, priority, 0x0);
CHECK_OFFSET(s_unit_dialogue_request, entry_index, 0x2);
CHECK_OFFSET(s_unit_dialogue_request, entry_word, 0x2);
CHECK_OFFSET(s_unit_dialogue_request, sound_tag_index, 0x4);
CHECK_OFFSET(s_unit_dialogue_request, notification_delay_ticks, 0x8);
CHECK_OFFSET(s_unit_dialogue_request, post_playback_delay_ticks, 0xa);
CHECK_OFFSET(s_unit_dialogue_request, permutation, 0xc);
CHECK_OFFSET(s_unit_dialogue_request, permutation_word, 0xc);
CHECK_OFFSET(s_unit_dialogue_request, record_index, 0x10);
CHECK_OFFSET(s_unit_dialogue_request, context, 0x14);

/* What a unit is saying: the voice that its model supplies, the current line and the delays between cries. */
struct s_unit_dialogue_state
{
	long tag_index; /* dialogue tag chosen for the model variant, or NONE */
	long definition_name; /* voice name used to match actors to scene roles */
	long playback_label; /* sound playback settings from the model or a variant */
	s_unit_dialogue_request request; /* priority zero frees the speaker */
	short cry_memory_ticks; /* cry_count falls by one when the timer expires */
	short cry_count; /* three recent cries block another ordinary cry */
	short cry_pause_ticks; /* ordinary cries wait half a second, or two after the third */
	short severe_cry_ticks; /* a severe cry blocks all injury cries for two seconds */
	// The purpose of this field is unknown. Only the creation of the unit writes it.
	long unused_output; /* always NONE. unit_dialogue_can_start can hand it out, but no caller asks for it. */
	byte started; /* set on the first update, or immediately when adopting a playing sound */
	byte listeners_notified;
	byte sound_finished; /* set on the first update that begins with no sound ticks left */
	byte unknown4b[0x1];
	short sound_ticks; /* ticks left in the line, even for a silent line */
	short notification_ticks; /* Ticks until listeners hear of the line, unless the line and its pause end sooner. */
	short pause_ticks; /* counts down after playback */
	byte unknown52[0x2];
	long playing_sound_index; /* NONE before playback and cleared when sound_ticks reaches zero */
};
CHECK_SIZE(s_unit_dialogue_state, 0x58);
CHECK_OFFSET(s_unit_dialogue_state, tag_index, 0x0);
CHECK_OFFSET(s_unit_dialogue_state, definition_name, 0x4);
CHECK_OFFSET(s_unit_dialogue_state, playback_label, 0x8);
CHECK_OFFSET(s_unit_dialogue_state, request, 0xc);
CHECK_OFFSET(s_unit_dialogue_state, cry_memory_ticks, 0x3c);
CHECK_OFFSET(s_unit_dialogue_state, cry_count, 0x3e);
CHECK_OFFSET(s_unit_dialogue_state, cry_pause_ticks, 0x40);
CHECK_OFFSET(s_unit_dialogue_state, severe_cry_ticks, 0x42);
CHECK_OFFSET(s_unit_dialogue_state, unused_output, 0x44);
CHECK_OFFSET(s_unit_dialogue_state, started, 0x48);
CHECK_OFFSET(s_unit_dialogue_state, listeners_notified, 0x49);
CHECK_OFFSET(s_unit_dialogue_state, sound_finished, 0x4a);
CHECK_OFFSET(s_unit_dialogue_state, sound_ticks, 0x4c);
CHECK_OFFSET(s_unit_dialogue_state, notification_ticks, 0x4e);
CHECK_OFFSET(s_unit_dialogue_state, pause_ticks, 0x50);
CHECK_OFFSET(s_unit_dialogue_state, playing_sound_index, 0x54);

#endif
