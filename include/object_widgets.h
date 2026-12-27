/* Each object links its antennas, cloth and liquids in one list. Each type keeps its own pool. */

#ifndef OBJECT_WIDGETS_H
#define OBJECT_WIDGETS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum { k_object_widget_type_count = 3 };

/* A widget type pairs its tag group with the routines that update and draw its instances.
   The 32-bit field after the group tag is zero for all three types. Its purpose is unknown. */
struct s_widget_type
{
	long group_tag;
	long unknown04;
	void (*initialize)(void);
	void (*activate)(void);
	void (*deactivate)(void);
	void *dispose_type;
	long (__stdcall *create)(long tag_index, long object_index); /* Handle in this type's pool, or NONE on failure. */
	void (__stdcall *dispose)(long handle);
	void (__stdcall *advance_simulation)(long elapsed_seconds_bits);
	long catch_up; /* Antennas can catch up after a pause. */
	long draw_pass_function; /* Cloth supplies a pass for the render queue. */
	void (__stdcall *callback)(void *context); /* Draws transparent cloth layers. */
	long (__stdcall *get_material)(long handle);
	void (__stdcall *draw)(short group, long handle);
};
CHECK_SIZE(s_widget_type, 0x38);
CHECK_OFFSET(s_widget_type, dispose_type, 0x14);

extern s_widget_type g_object_widget_type_table[k_object_widget_type_count];

/* Allocates the pool of 64 widgets and initializes each widget type. */
void __fastcall object_widgets_initialize(void);

/* Empties and enables the widget pool and activates each widget type for a new map. */
void __fastcall object_widgets_on_map_load(void);

/* Deactivates the widget types and marks the widget pool invalid when a map ends. */
void __fastcall object_widgets_on_map_unload(void);

/* Updates all widget types. The argument holds the frame time as the bits of a real in seconds.
   Cloth ignores it and takes one step per call. */
void __stdcall object_widgets_update_frame(long elapsed_seconds_bits);

/* Creates the widgets that a new object's definition asks for and links them to the object. A widget is
   left out when its type fails to create it. */
void __fastcall object_widgets_new(long object_index);

/* Releases each widget from its type's pool before freeing its entry in the shared widget list. */
void __fastcall object_widgets_delete(long object_index);

/* Removes the first widget with this handle, regardless of type. A handle of NONE matches nothing. */
void __fastcall object_widget_delete(long object_index, long handle);

/* Queues cloth surfaces and, in the view group only, antennas for transparent drawing. Liquids skip
   this path. The object's visibility flags gate the lighting and shadow queues. */
void __stdcall object_widgets_submit_for_draw(long object_index, short group, dword flags);

#endif
