// @flags /O1 /Oi /arch:SSE /Gr
/* Fills in one item of the online Y menu's recent players list. It is a file of its own, with other build
   flags than the rest of the list in online_y_menu_lists.cpp, to match the original's code. */

#include "base_definitions.h"
#include <string.h>
#include "data_array.h"
#include "screen_widgets.h"
#include "online_y_menu.h"
#include "settings_and_options_screens.h"
#include "friends_and_clan_lists.h"
#include "online_friends.h"
#include "online_y_menu_lists.h"

bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);

#include <wchar.h>
struct s_y_menu_recent_players_screen_view;
inline __declspec(noinline) long y_menu_recent_players_list_is_current(s_y_menu_recent_players_screen_view *screen);
struct s_name_buffer;
void name_buffer_set(s_name_buffer *buffer, wchar_t const *name);
bool network_session_interface_has_user(XUID const *xuid);
long session_active_find_xuid(XUID const *xuid);
long voice_find_player(long controller);
bool voice_port_flag0_only(long port);
bool voice_port_flag1(long port);
bool voice_test_unknownF0(long port, long bit);
bool voice_player_is_speaking(long player);
bool session_party_has_xuid(XUID const *xuid);
long session_party_find_xuid(XUID const *xuid);
bool session_leader_has_player(long player_index);
struct s_picture_widget_view;
void bitmap_widget_set_frame(s_picture_widget_view *widget, short index);
struct s_player_status_values;
struct s_player_status_source;
void player_configuration_get_appearance(s_player_status_values *values, s_player_status_source const *source);
void widget_item_set_value_range(long value, s_widget_item *item);
void widget_populate_item_groups(s_widget_item *items, c_ui_widget *widget, long count);

/* Fills in a recent player's item, only while the recent players tab shows: gamertag, status text and the
   voice, session and invitation icons. The icons have the frames of y_menu_fill_player_row; 30 is a player
   who talks. */
// @retail 0x2b3a9d
void c_y_menu_recent_players_list::v20(c_ui_widget *item, long index)
{
    if (!(byte)y_menu_recent_players_list_is_current((s_y_menu_recent_players_screen_view *)parent->parent->parent) || !data)
        return;
    c_ui_widget *name = item->find_child(6, 0, false);
    c_label_widget_base *status = (c_label_widget_base *)item->find_child(6, 1, false);
    c_ui_widget *invite = item->find_child(8, 3, false);
    c_ui_widget *session = item->find_child(8, 5, false);
    c_ui_widget *voice = item->find_child(8, 4, false);
    long datum_index = widget_item(item)->datum_index;
    if (datum_index != NONE)
    {
        s_recent_player_datum *datum = &((s_recent_player_datum *)data->data)[datum_index & 0xffff];
        byte zero[12] = { 0 };
        word display_name[256];
        display_name[0] = 0;
        bool has_identifier = memcmp(&datum->player, zero, sizeof(zero)) != 0;
        XUID const *xuid = (XUID const *)&datum->player;
        bool in_session = false;
        dword friend_flags = 0;
        if (has_identifier)
        {
            name_buffer_set((s_name_buffer *)display_name, (wchar_t const *)datum->player.name);
            in_session = network_session_interface_has_user(xuid);
            friend_flags = friend_get_flags(xuid);
        }
        else
        {
            wcsncpy((wchar_t *)display_name, L"", 255);
            display_name[255] = 0;
        }
        long player = in_session ? session_active_find_xuid(xuid) : NONE;
        long local_player = voice_find_player(controller_index);
        bool has_voice = player != NONE ? voice_port_flag0_only(player) : false;
        bool unavailable = !has_voice || (player != NONE ? voice_port_flag1(player) : false);
        bool muted = player != NONE && local_player != NONE ? voice_test_unknownF0(local_player, player) : false;
        bool speaking = player != NONE ? voice_player_is_speaking(player) : false;
        /* blocked means that a game invitation from the player waits, and invitation that the user has sent
           the player a friend request. */
        bool blocked = false;
        bool active = false;
        bool joinable = false;
        bool invitation = (friend_flags >> 5) & 1;
        if (in_session)
        {
            active = session_party_has_xuid(xuid);
            if (active)
            {
                long player_index = session_party_find_xuid(xuid);
                if (player_index != NONE && session_leader_has_player(player_index))
                    joinable = true;
            }
        }
        c_online_y_menu_screen *screen = (c_online_y_menu_screen *)parent->parent->parent;
        long count = screen->message_count;
        s_entry *messages = screen->messages;
        for (long i = 0; i < count; ++i)
        {
            s_entry *message = &messages[i];
            XUID const *sender = 0;
            if (message)
                sender = (XUID const *)message;
            if (xuid_equal(xuid, sender, false) && (message->flags & 0x800))
            {
                blocked = true;
                break;
            }
        }
        if (name)
            name->widget_get_text_buffer()->set_text(display_name);
        if (status)
        {
            if (blocked) status->widget_text_set_from_screen(0x15000269);
            else if (joinable) status->widget_text_set_from_screen(0x18000250);
            else if (active) status->widget_text_set_from_screen(0x14000251);
            else if (in_session) status->widget_text_set_from_screen(0x13000252);
            else status->widget_text_set_from_screen(0xd00027f);
        }
        if (voice)
        {
            if (in_session && muted)
            {
                voice->is_visible = true;
                bitmap_widget_set_frame((s_picture_widget_view *)voice, 3);
            }
            else if (in_session && speaking)
            {
                voice->is_visible = true;
                bitmap_widget_set_frame((s_picture_widget_view *)voice, 30);
            }
            else if (in_session && unavailable)
            {
                voice->is_visible = true;
                bitmap_widget_set_frame((s_picture_widget_view *)voice, 5);
            }
            else if (in_session && has_voice)
            {
                voice->is_visible = true;
                bitmap_widget_set_frame((s_picture_widget_view *)voice, 4);
            }
            else voice->is_visible = false;
        }
        if (session)
        {
            if (active)
            {
                session->is_visible = true;
                if (joinable)
                    bitmap_widget_set_frame((s_picture_widget_view *)session, 29);
                else
                    bitmap_widget_set_frame((s_picture_widget_view *)session, 19);
            }
            else if (in_session)
            {
                session->is_visible = true;
                bitmap_widget_set_frame((s_picture_widget_view *)session, 0);
            }
            else session->is_visible = false;
        }
        if (invite)
        {
            if (blocked)
            {
                invite->is_visible = true;
                bitmap_widget_set_frame((s_picture_widget_view *)invite, 18);
            }
            else if (invitation)
            {
                invite->is_visible = true;
                bitmap_widget_set_frame((s_picture_widget_view *)invite, 2);
            }
            else invite->is_visible = false;
        }
        s_widget_item layout;
        if (has_identifier)
        {
            dword values[4];
            player_configuration_get_appearance((s_player_status_values *)values, (s_player_status_source const *)xuid);
            widget_item_set_value_range(datum->player.range_value, &layout);
            word *name_text = datum->player.name;
            memcpy(layout.appearance, values, sizeof(values));
            layout.flags |= 2;
            layout.display_text = (long)name_text;
            layout.flags |= 1;
        }
        else
        {
            layout.shows_placeholder = true;
            layout.flags = 0x20;
        }
        widget_populate_item_groups(&layout, item, 1);
    }
    else
        widget_populate_item_groups(0, item, 0);
}
