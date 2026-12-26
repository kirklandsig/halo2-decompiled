/* Weapon and unit actions can take a player out of zoom. */

#ifndef UNIT_WEAPON_ZOOM_H
#define UNIT_WEAPON_ZOOM_H

/* Clear current and requested zoom, including local controls, unless keep_weapon_zoom is set
   and the primary weapon can zoom now. For a local player leaving zoom, use the weapon's
   zoom-out sound if it can zoom now, otherwise the global sound. A missing sound leaves silence. */
void __fastcall unit_zoom_cancel(long unit_index, bool keep_weapon_zoom);

#endif
