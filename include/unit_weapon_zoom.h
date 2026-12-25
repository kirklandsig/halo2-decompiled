/* Unit and weapon actions can cancel zoom. */

#ifndef UNIT_WEAPON_ZOOM_H
#define UNIT_WEAPON_ZOOM_H

/* With keep_weapon_zoom set, zoom stays in effect only if the current weapon can zoom now. */
void __fastcall unit_zoom_cancel(long unit_index, bool keep_weapon_zoom);

#endif
