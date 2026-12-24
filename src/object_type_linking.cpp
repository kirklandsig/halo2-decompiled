// @flags /O2 /Ob1 /arch:SSE /Gr
/* OBJECT_TYPE_LINKING.CPP: the object type definitions: the type of a tag, the
   list of types their initialize runs through, and per-object-type event
   dispatch (continued in unknown_108a90.cpp and unknown_108fd0.cpp) */

#include "base_definitions.h"
#include "globals.h"
#include "object_lifecycle.h"

struct s_object_type_structure_callbacks
{
	byte unknown00[0x20];
	void (__stdcall *on_structure_loaded)(long);
	void (__stdcall *on_structure_unloading)(long);
	void (__stdcall *adjust_placement)(void *);
};

struct s_object_type_list_entry
{
	byte unknown00[4];
	dword group_tag;
	byte unknown08[8];
	void (*initialize)(void);
	byte unknown14[0x84 - 0x14];
	s_object_type_list_entry *handlers[16];
	s_object_type_list_entry *next;
};

struct s_object_type_view
{
	byte unknown00[0xaa];
	signed char type;
};

struct s_object_type_header
{
	byte unknown00[8];
	s_object_type_view *object;
};

struct s_tag_group_entry
{
	dword group_tag;
};

/* the first object type definition of the list the initialize runs through
   (defined in object_lifecycle.cpp) */
#define FIRST_OBJECT_TYPE_DEFINITION (*(s_object_type_list_entry **)&g_object_type_list)

#define OBJECT_TYPE_DEFINITIONS ((s_object_type_list_entry **)g_object_type_definition_table)
#define OBJECT_TYPE_DEFINITION_1088a0(index) (OBJECT_TYPE_DEFINITIONS[((s_object_type_header *)g_object_headers->data)[(index) & 0xFFFF].object->type])

// Returns the object type whose tag group is that of the given definition, or NONE.
// @retail 0x1088a0
long object_type_find_by_tag(long tag_index)
{
	long const *tag_index_ptr = &tag_index;
	dword group_tag = ((s_tag_group_entry *)&g_tag_instances[(short)*tag_index_ptr])->group_tag;

	long result = NONE;

	for (long type = 0; type < 13; type++)
	{
		if (OBJECT_TYPE_DEFINITIONS[type]->group_tag == group_tag)
		{
			result = type;
			break;
		}
	}
	return result;
}

// Links all object types and the types they build on in one list and runs their setup functions.
// @retail 0x1088e0
void object_type_list_link(void)
{
	s_object_type_list_entry **next = &FIRST_OBJECT_TYPE_DEFINITION;

	for (long type = 0; type < 13; type++)
	{
		s_object_type_list_entry *definition = OBJECT_TYPE_DEFINITIONS[type];

		*next = definition;
		next = &definition->next;
		for (short i = 0; i < sizeof(definition->handlers) / sizeof(definition->handlers[0]); i++)
		{
			s_object_type_list_entry *parent = definition->handlers[i];
			if (!parent)
				break;
			if (!parent->next)
			{
				*next = parent;
				next = &parent->next;
			}
		}
	}
	*next = NULL;
	for (s_object_type_list_entry *definition = FIRST_OBJECT_TYPE_DEFINITION; definition; definition = definition->next)
	{
		if (definition->initialize)
			definition->initialize();
	}
}

// Tells each of the object's types that a new part of the map is in use.
// @retail 0x108960
void object_dispatch_structure_loaded(long object_index)
{
	s_object_type_list_entry *definition = OBJECT_TYPE_DEFINITION_1088a0(object_index);
	short i = 0;
	s_object_type_list_entry **slot = &definition->handlers[0];
	while (definition->handlers[i])
	{
		s_object_type_structure_callbacks *handlers = (s_object_type_structure_callbacks *)*slot;
		if (handlers->on_structure_loaded)
		{
			handlers->on_structure_loaded(object_index);
		}
		i++;
		slot = &definition->handlers[i];
	}
}

// Tells each of the object's types that the current part of the map is about to go away.
// @retail 0x1089d0
void object_dispatch_structure_unloading(long object_index)
{
	s_object_type_list_entry *definition = OBJECT_TYPE_DEFINITION_1088a0(object_index);
	short i = 0;
	s_object_type_list_entry **slot = &definition->handlers[0];
	while (definition->handlers[i])
	{
		s_object_type_structure_callbacks *handlers = (s_object_type_structure_callbacks *)*slot;
		if (handlers->on_structure_unloading)
		{
			handlers->on_structure_unloading(object_index);
		}
		i++;
		slot = &definition->handlers[i];
	}
}

// Lets each type of the object to be created change its placement first.
// @retail 0x108a40
void object_dispatch_adjust_placement(long *placement)
{
	s_object_type_list_entry *definition = OBJECT_TYPE_DEFINITIONS[object_type_find_by_tag(*placement)];
	short i = 0;
	s_object_type_list_entry **slot = &definition->handlers[0];
	while (definition->handlers[i])
	{
		s_object_type_structure_callbacks *handlers = (s_object_type_structure_callbacks *)*slot;
		if (handlers->adjust_placement)
		{
			handlers->adjust_placement(placement);
		}
		i++;
		slot = &definition->handlers[i];
	}
}
