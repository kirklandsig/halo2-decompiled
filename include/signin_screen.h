/* Up to four local players can sign in here, one per controller. */

#ifndef SIGNIN_SCREEN_H
#define SIGNIN_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

c_ui_screen *__stdcall signin_screen_load_campaign(s_screen_parameters *parameters);
c_ui_screen *__stdcall signin_screen_load_split_screen(s_screen_parameters *parameters);
c_ui_screen *__stdcall signin_screen_load_system_link(s_screen_parameters *parameters);
c_ui_screen *__stdcall signin_screen_load_xbox_live(s_screen_parameters *parameters);
c_ui_screen *__stdcall signin_screen_load_join_invite(s_screen_parameters *parameters);

#endif
