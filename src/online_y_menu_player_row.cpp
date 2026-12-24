// @flags /O1 /Oi /arch:SSE /Gr
/* Fills in one item of the online Y menu's friends or clan members list. It is a file of its own, with
   other build flags than online_y_menu_lists.cpp, to match the original's code. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "data_array.h"
#include "globals.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "online_y_menu.h"
#include "online_message_entries.h"

struct s_friend;
void friend_get_online_friend(s_friend const *player, XONLINE_FRIEND *result);

#include <string.h>
#include <wchar.h>
struct s_friend_request { byte data[0x6a2]; };
bool friend_request_get(s_friend_request *request);
struct s_name_buffer;
void name_buffer_set(s_name_buffer *buffer, wchar_t const *name);
void player_slot_get_online_user(long player, dword *out);
bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);
bool network_session_interface_has_user(XUID const *xuid);
long session_active_find_xuid(XUID const *xuid);
long voice_find_player(long controller);
bool voice_port_flag0_only(long port);
bool voice_port_flag1(long port);
bool voice_test_unknownF0(long port, long bit);
bool network_session_manager_session_unready();
bool session_party_has_xuid(XUID const *xuid);
long session_party_find_xuid(XUID const *xuid);
bool session_leader_has_player(long player_index);
bool online_friend_is_in_this_title(XONLINE_FRIEND const *friend_);
bool online_title_is_this_title(DWORD title_id);
void online_friend_get_title_name(XONLINE_FRIEND const *friend_, wchar_t *name, short name_length);

/* What a friend in this game does (online_friend_get_presence_status). lobby_privacy is 0 without a lobby,
   else the lobby's privacy setting plus one. */
struct s_friend_presence_status
{
    long state;
    dword lobby_privacy;
    dword multiplayer_mode;
    word time0c;
    word time0e;
};
bool online_friend_get_presence_status(XONLINE_FRIEND const *friend_, s_friend_presence_status *status);
dword unicode_string_length_bounded(word const *text);
word *unicode_string_append(word *destination, word const *source, long maximum_count);
word *unicode_string_format(word *buffer, word const *format, ...);
struct s_picture_widget_view;
void bitmap_widget_set_frame(s_picture_widget_view *widget, short index);
struct s_cached_player_identity;
void player_configuration_cache_get_player(s_cached_player_identity const *identity, s_recent_player *player);
struct s_player_status_values;
struct s_player_status_source;
void player_configuration_get_appearance(s_player_status_values *values, s_player_status_source const *source);
void widget_item_set_value_range(long value, s_widget_item *item);
void widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count);

/* Finds a user in the party and tells whether the user is in it; NONE when not. */
PRIVATE __forceinline long y_menu_find_party_player(XUID const *xuid, bool *active)
{
 long result;
 if (network_session_manager_session_unready() && session_party_has_xuid(xuid))
 {
  *active = true;
  result = session_party_find_xuid(xuid);
 }
 else
 {
  *active = false;
  result = NONE;
 }
 return result;
}

/* Fills in one row of the friends list (friends is true) or the clan members list: the name, the status
   text and the invitation, session and voice icons. An empty row holds no player; its text offers an action
   instead, with one text for the friends and two for the clan, depending on whether the user has one. */
// @retail 0x2b2ed4
void __stdcall y_menu_fill_player_row(c_y_menu_list *list, bool friends, bool empty,
    c_ui_widget *item, s_friend *datum)
{
    if (!datum) return;
    /* A buffer for the strings of the screen. */
    struct s_string_buffer
    {
        word text[0x100];
        void load(c_widget *screen, long handle) { screen->screen_get_string(handle, text); }
    };
    c_ui_widget *name = item->find_child(6, 0, false);
    c_label_widget_base *status = (c_label_widget_base *)item->find_child(6, 1, false);
    c_ui_widget *invite = item->find_child(8, 3, false);
    c_ui_widget *session = item->find_child(8, 5, false);
    c_ui_widget *voice = item->find_child(8, 4, false);
    s_string_buffer display_name;
    display_name.text[0] = 0;
    long invitations = 0;
    bool online, voice_enabled, pending, outgoing;
    bool player_pending, player_outgoing, received, sent, declined;
    bool in_session, voice_available, voice_disabled, muted;
    bool active, joinable, self;
    if (empty)
    {
        s_friend_request request;
        if (friends)
            display_name.load((c_widget *)list->get_screen(), 0x1600029e);
        else if (friend_request_get(&request))
            display_name.load((c_widget *)list->get_screen(), 0x180002a2);
        else
            display_name.load((c_widget *)list->get_screen(), 0xb0002e7);
        online = false;
        voice_enabled = false;
        pending = false;
        outgoing = false;
        received = false;
        sent = false;
        player_pending = false;
        player_outgoing = false;
        in_session = false;
        voice_available = false;
        voice_disabled = false;
        muted = false;
        active = false;
        joinable = false;
        self = false;
        declined = false;
    }
    else
    {
        dword flags = *(dword *)((byte *)datum + 0x20);
        dword identity[28];
        player_slot_get_online_user(list->get_controller_index(), identity);
        XUID const *xuid = (XUID const *)((byte *)datum + 4);
        self = xuid_equal(xuid, (XUID *)identity, false);
        if (!self)
        {
            /* Counts the messages from the player: all but clan invitations for a friend, all but friend
               requests for a clan member. */
            long count;
            s_entry *items = (s_entry *)list->get_items(&count);
            for (long i = 0; i < count; ++i)
            {
                s_entry *entry = &items[i];
                XUID const *other = NULL;
                if (entry) other = (XUID const *)entry;
                if (xuid_equal(xuid, other, false))
                {
                    dword entry_flags = entry->flags;
                    if ((friends && !(bool)((entry_flags >> 12) & 1)) ||
                        (!friends && !(bool)((entry_flags >> 10) & 1)))
                    {
                        flags |= 0x200;
                        ++invitations;
                    }
                }
            }
        }
        name_buffer_set((s_name_buffer *)display_name.text, (wchar_t *)((byte *)datum + 0x3c));
        /* The bits are those of online_friend_state_get_flags and 0x200 from above. pending and outgoing
           are a friend request received and sent, player_pending and player_outgoing a clan invitation
           received and sent. sent means that a message from the player waits, and declined that the user
           has invited the player to a game. */
        pending = (bool)((flags >> 4) & 1);
        outgoing = (bool)((flags >> 5) & 1);
        player_pending = (bool)((flags >> 10) & 1);
        player_outgoing = (bool)((flags >> 11) & 1);
        in_session = network_session_interface_has_user(xuid);
        long player = in_session ? session_active_find_xuid(xuid) : NONE;
        long local = voice_find_player(list->controller_index);
        voice_available = player != NONE ? voice_port_flag0_only(player) : false;
        voice_disabled = !voice_available || (player != NONE ? voice_port_flag1(player) : false);
        muted = player != NONE && local != NONE ? voice_test_unknownF0(local, player) : false;
        long active_player = y_menu_find_party_player(xuid, &active);
        joinable = active_player != NONE && active && session_leader_has_player(active_player);
        bool allowed = friends ? !outgoing && !pending : !player_outgoing && !player_pending;
        online = allowed && (flags & 1);
        voice_enabled = online && (flags & 2);
        received = online && (flags & 0x80);
        sent = allowed && (flags & 0x200);
        declined = allowed && (flags & 0x100);
    }
    if (name) name->widget_get_text_buffer()->set_text(display_name.text);
    if (status)
    {
        s_string_buffer message;
        message.text[0] = 0;
        status->is_visible = (!empty && !self) ? true : false;
        long text = NONE;
        if (pending && friends) text = 0x16000266;
        else if (player_pending && !friends) text = 0x140002e8;
        else if (received && invitations > 0)
        {
            XONLINE_FRIEND friend_;
            friend_get_online_friend(datum, &friend_);
            if (online_friend_is_in_this_title(&friend_)) text = 0x15000269;
            else text = 0x1a000268;
        }
        else if (player_outgoing && !friends) text = 0x100002e9;
        else if (outgoing && friends) text = 0x12000267;
        else if (online)
        {
            word title[256];
            s_string_buffer suffix;
            title[0] = 0;
            suffix.text[0] = 0;
            XONLINE_FRIEND friend_;
            friend_get_online_friend(datum, &friend_);
            online_friend_get_title_name(&friend_, (wchar_t *)title, 256);
            s_friend_presence_status presence;
            bool known = online_friend_get_presence_status(&friend_, &presence);
            if (online_title_is_this_title(friend_.dwTitleID) && known)
            {
                XNKID zero = {0};
                bool can_join = memcmp(&friend_.sessionID, &zero, sizeof(zero)) != 0 &&
                    (*(dword *)((byte *)datum + 0x20) & 8) && !active;
                if (joinable) message.load((c_widget *)list->get_screen(), 0x18000250);
                else if (active) message.load((c_widget *)list->get_screen(), 0x14000251);
                else if (in_session) message.load((c_widget *)list->get_screen(), 0x13000252);
                else if (presence.state == 1)
                {
                    if (presence.lobby_privacy)
                    {
                        message.load((c_widget *)list->get_screen(), 0x11000253);
                        switch (presence.lobby_privacy)
                        {
                        case 2:
                            suffix.load((c_widget *)list->get_screen(), 0x12000255);
                            unicode_string_append(message.text, suffix.text, 256);
                            message.text[255] = 0;
                            break;
                        case 3:
                            suffix.load((c_widget *)list->get_screen(), 0xd000254);
                            unicode_string_append(message.text, suffix.text, 256);
                            message.text[255] = 0;
                            break;
                        default:
                            if (!can_join)
                            {
                                suffix.load((c_widget *)list->get_screen(), 0x13000257);
                                unicode_string_append(message.text, suffix.text, 256);
                                message.text[255] = 0;
                            }
                            else
                            {
                                suffix.load((c_widget *)list->get_screen(), 0xf000256);
                                unicode_string_append(message.text, suffix.text, 256);
                                message.text[255] = 0;
                            }
                            break;
                        }
                    }
                    else
                    {
                        message.load((c_widget *)list->get_screen(), 0xe000258);
                        suffix.load((c_widget *)list->get_screen(), 0x13000257);
                        unicode_string_append(message.text, suffix.text, 256);
                        message.text[255] = 0;
                    }
                }
                else if (presence.state == 5)
                {
                    message.load((c_widget *)list->get_screen(), 0x17000259);
                    suffix.load((c_widget *)list->get_screen(), 0x13000257);
                    unicode_string_append(message.text, suffix.text, 256);
                    message.text[255] = 0;
                }
                else if (presence.multiplayer_mode == 1)
                {
                    message.load((c_widget *)list->get_screen(), 0x1900025a);
                    switch (presence.lobby_privacy)
                    {
                    case 2:
                        suffix.load((c_widget *)list->get_screen(), 0x12000255);
                        unicode_string_append(message.text, suffix.text, 256);
                        message.text[255] = 0;
                        break;
                    case 3:
                        suffix.load((c_widget *)list->get_screen(), 0xd000254);
                        unicode_string_append(message.text, suffix.text, 256);
                        message.text[255] = 0;
                        break;
                    default:
                        if (can_join)
                        {
                            suffix.load((c_widget *)list->get_screen(), 0xf000256);
                            unicode_string_append(message.text, suffix.text, 256);
                            message.text[255] = 0;
                        }
                        else
                        {
                            suffix.load((c_widget *)list->get_screen(), 0x13000257);
                            unicode_string_append(message.text, suffix.text, 256);
                            message.text[255] = 0;
                        }
                        break;
                    }
                }
                else if (presence.multiplayer_mode == 2 || presence.multiplayer_mode == 3)
                {
                    message.load((c_widget *)list->get_screen(), 0x1500025b);
                    suffix.load((c_widget *)list->get_screen(), 0x13000257);
                    unicode_string_append(message.text, suffix.text, 256);
                    message.text[255] = 0;
                }
                else message.load((c_widget *)list->get_screen(), 0xe00024f);
            }
            else if (known && (long)unicode_string_length_bounded(title) > 0)
            {
                suffix.load((c_widget *)list->get_screen(), 0x1400025c);
                unicode_string_format(message.text, suffix.text, title);
                switch (presence.state)
                {
                case 1:
                    suffix.load((c_widget *)list->get_screen(), 0x1200025e);
                    unicode_string_append(message.text, suffix.text, 256);
                    message.text[255] = 0;
                    break;
                case 2:
                    suffix.load((c_widget *)list->get_screen(), 0x1600025f);
                    unicode_string_append(message.text, suffix.text, 256);
                    message.text[255] = 0;
                    break;
                case 3:
                    suffix.load((c_widget *)list->get_screen(), 0x11000260);
                    unicode_string_append(message.text, suffix.text, 256);
                    message.text[255] = 0;
                    break;
                case 4:
                    suffix.load((c_widget *)list->get_screen(), 0x1e000261);
                    unicode_string_append(message.text, suffix.text, 256);
                    message.text[255] = 0;
                    break;
                case 5:
                    suffix.load((c_widget *)list->get_screen(), 0x14000262);
                    unicode_string_append(message.text, suffix.text, 256);
                    message.text[255] = 0;
                    break;
                case 6:
                    suffix.load((c_widget *)list->get_screen(), 0x1b000263);
                    unicode_string_append(message.text, suffix.text, 256);
                    message.text[255] = 0;
                    break;
                }
            }
            else if ((long)unicode_string_length_bounded(title) > 0)
            {
                if ((bool)((*(dword *)((byte *)datum + 0x20) >> 2) & 1))
                    suffix.load((c_widget *)list->get_screen(), 0x1500025d);
                else
                    suffix.load((c_widget *)list->get_screen(), 0x1400025c);
                unicode_string_format(message.text, suffix.text, title);
            }
            else text = 0xe00024f;
        }
        else text = 0x700024e;
        if (text != NONE) status->widget_text_set_from_screen(text);
        else status->widget_get_text_buffer()->set_text(message.text);
    }
    /* The frames of the icon: 1 and 2 are a request received and sent, 6 one message, 9 to 16 two to nine
       messages and 17 more. 18, 20 to 27 and 28 are the same numbers of messages when the player has
       invited the user to a game. 7 is a game invitation the user has sent. */
    if (invite)
    {
        if (self) invite->is_visible = false;
        else if (invitations >= 10)
        {
            invite->is_visible = true;
            if (received) bitmap_widget_set_frame((s_picture_widget_view *)invite, 28);
            else bitmap_widget_set_frame((s_picture_widget_view *)invite, 17);
        }
        else if (invitations > 1)
        {
            invite->is_visible = true;
            if (received) bitmap_widget_set_frame((s_picture_widget_view *)invite, (short)(invitations + 18));
            else bitmap_widget_set_frame((s_picture_widget_view *)invite, (short)(invitations + 7));
        }
        else if ((player_pending && !friends) || (pending && friends))
        {
            invite->is_visible = true;
            bitmap_widget_set_frame((s_picture_widget_view *)invite, 1);
        }
        else if (received && invitations > 0)
        {
            invite->is_visible = true;
            bitmap_widget_set_frame((s_picture_widget_view *)invite, 18);
        }
        else if (sent)
        {
            invite->is_visible = true;
            bitmap_widget_set_frame((s_picture_widget_view *)invite, 6);
        }
        else if ((player_outgoing && !friends) || (outgoing && friends))
        {
            invite->is_visible = true;
            bitmap_widget_set_frame((s_picture_widget_view *)invite, 2);
        }
        else if (declined)
        {
            invite->is_visible = true;
            bitmap_widget_set_frame((s_picture_widget_view *)invite, 7);
        }
        else invite->is_visible = false;
    }
    /* Frame 29: the player's machine leads the party; 19: the player is in the party; 0: online. */
    if (session)
    {
        if (online)
        {
            session->is_visible = true;
            if (joinable) bitmap_widget_set_frame((s_picture_widget_view *)session, 29);
            else if (active) bitmap_widget_set_frame((s_picture_widget_view *)session, 19);
            else bitmap_widget_set_frame((s_picture_widget_view *)session, 0);
        }
        else session->is_visible = false;
    }
    /* Frame 3: muted by the user; 5: the player cannot talk or has voice off; 4: the player can talk. */
    if (voice)
    {
        if (in_session)
        {
            if (muted)
            {
                voice->is_visible = true;
                bitmap_widget_set_frame((s_picture_widget_view *)voice, 3);
            }
            else if (voice_disabled)
            {
                voice->is_visible = true;
                bitmap_widget_set_frame((s_picture_widget_view *)voice, 5);
            }
            else if (voice_available)
            {
                voice->is_visible = true;
                bitmap_widget_set_frame((s_picture_widget_view *)voice, 4);
            }
            else voice->is_visible = false;
        }
        else if (voice_enabled)
        {
            voice->is_visible = true;
            bitmap_widget_set_frame((s_picture_widget_view *)voice, 4);
        }
        else voice->is_visible = false;
    }
    s_recent_player player;
    s_widget_item layout;
    dword values[4];
    layout.flags = 0;
    player_configuration_cache_get_player((s_cached_player_identity *)((byte *)datum + 4), &player);
    player_configuration_get_appearance((s_player_status_values *)values, (s_player_status_source *)&player);
    widget_item_set_value_range(empty ? NONE : *(signed char *)((byte *)&player + 0x56), &layout);
    memcpy(layout.appearance, values, sizeof(values));
    layout.flags |= 2;
    layout.display_text = 0;
    layout.flags |= 1;
    widget_populate_item_groups(&layout, item, 1);
}
