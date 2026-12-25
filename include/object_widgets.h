/* The widgets of objects: antennas, cloths and liquids that hang on an object and move by themselves. */

#ifndef OBJECT_WIDGETS_H
#define OBJECT_WIDGETS_H

#include "base_definitions.h"

struct s_widget_type;

/* Allocates the pool of 64 widgets and initializes each widget type. */
void __fastcall object_widgets_initialize(void);

/* Empties and enables the widget pool and activates each widget type for a new map. */
void __fastcall object_widgets_on_map_load(void);

/* Deactivates the widget types and marks the widget pool invalid when a map ends. */
void __fastcall object_widgets_on_map_unload(void);

void __stdcall object_widgets_update_frame(long elapsed_seconds_bits);

/* Creates the widgets that a new object's definition asks for and links them to the object. A widget is
   left out when its type fails to create it. */
void __fastcall object_widgets_new(long object_index);

/* Releases each widget from its type's pool before freeing its entry in the shared widget list. */
void __fastcall object_widgets_delete(long object_index);

/* Removes the first widget with this handle, regardless of type. A handle of NONE matches nothing. */
void __fastcall object_widget_delete(long object_index, long handle);

/* Draws the widgets of an object in a render group, through the render queue or directly, as their type
   does. */
void __stdcall object_widgets_submit_for_draw(long object_index, short group, dword flags);

extern s_widget_type g_object_widget_type_table[3];

#endif
