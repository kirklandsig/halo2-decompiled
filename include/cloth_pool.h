/* The object widget system uses g_object_widget_type_table to manage up to eight cloths attached to
   objects and to look up their drawing materials. */

#ifndef CLOTH_POOL_H
#define CLOTH_POOL_H

/* Creates the pool of 8 cloths. */
void __stdcall cloths_initialize();

/* Makes the cloth pool valid and empties it. */
void __stdcall cloths_activate();

void __stdcall cloths_deactivate();
void __stdcall cloths_dispose();

/* Gives a cloth back to the pool. */
void __stdcall cloth_delete(long index);

/* Returns the tag index of the material that a cloth is drawn with. */
long __stdcall cloth_get_material(long index);

#endif
