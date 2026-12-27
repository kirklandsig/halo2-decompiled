/* Manages the pool of up to eight cloths attached to objects and looks up their drawing materials.
   Object widgets are attachments such as antennas, cloth and liquids. The widget table in
   object_widgets.cpp (g_object_widget_type_table) calls these functions. */

#ifndef CLOTH_POOL_H
#define CLOTH_POOL_H

/* Creates the pool of 8 cloths. */
void __stdcall cloths_initialize();

/* Makes the cloth pool valid and empties it. */
void __stdcall cloths_activate();

/* Marks the pool invalid without releasing its entries. */
void __stdcall cloths_deactivate();

/* Disposes of the pool if present and clears g_cloths. */
void __stdcall cloths_dispose();

/* Gives a cloth back to the pool. */
void __stdcall cloth_delete(long cloth_index);

/* Returns the cloth's material tag index. For NONE, cloth_draw_pass uses the default material. */
long __stdcall cloth_get_material(long cloth_index);

#endif
