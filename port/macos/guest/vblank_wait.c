/* port/macos/guest/vblank_wait.c: the game's wait for the vertical blank (main_time_wait_for_vblank, retail 0x12b2e0)
 * loops on the count of blanks with nothing in between, as a console with one program may. On a Mac that keeps a whole
 * core busy for most of every frame. This stands before the game's function: it sleeps until the count the game waits
 * for has come, then runs the game's own, which finds its loop done. link_game.py gives the game's function the name
 * port_mac_vblank_original. */

extern void __stdcall Sleep(unsigned long milliseconds);
extern void port_mac_vblank_original(void) __asm__("port_mac_vblank_original");
/* s_counters_storage.current is its first member */
extern volatile long long port_mac_vblank_count __asm__("?g_counters_storage@@3Us_counters_storage@@A");
extern long long port_mac_last_frame_vblank_count
    __asm__("?g_main_time_last_frame_vblank_count@@3Us_connection_counter@@A");

void port_mac_vblank_wait(void) __asm__("?main_time_wait_for_vblank@@YAXXZ");

void port_mac_vblank_wait(void)
{
    while (port_mac_vblank_count < port_mac_last_frame_vblank_count - 1)
        Sleep(1);
    port_mac_vblank_original();
}
