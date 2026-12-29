// @flags /O2 /arch:SSE /Gr
/* The two interfaces through which the particle code reads its tags: one for particles ('prt3'), which are
   drawn as sprites, and one for particle models ('PRTM'). Start at particle_get_tag_interface in particle_tag_interface.cpp.
   It selects the shared interface for the tag's group and points it at the new tag. */

#include "base_definitions.h"
#include "globals.h"
#include "effects.h"
#include "particle_render_passes.h"
#include "particle_tag_views.h"
#include "tag_function_data.h"

// What the particle code can ask of a tag of either kind. The two classes below answer for one kind each.
// Callers see the same virtual slots as c_particle_tag_interface in effects.h. Here the effect groups, the index
// into system_entries and both addresses passed to render are longs.
// marker_names can point the emission of a child system up or down.
class c_particle_definition_interface
{
public:
	virtual long impact_effect_group()
	{
		return 0;
	}
	virtual long impact_effect_index()
	{
		return 0;
	}
	virtual long death_effect_group()
	{
		return 0;
	}
	virtual long death_effect_index()
	{
		return 0;
	}
	virtual long birth_effect_group()
	{
		return NONE;
	}
	virtual long birth_effect_index()
	{
		return NONE;
	}
	virtual long particle_system_count()
	{
		return 0;
	}
	virtual s_effect_particle_system_definition *particle_system_at(long index)
	{
		return 0;
	}
	virtual long marker_name_count()
	{
		return 0;
	}
	virtual long const *marker_names()
	{
		return 0;
	}
	virtual long const *shader_reference()
	{
		return 0;
	}
	virtual void render(long particle_system, long particle_location, long stage, long pass)
	{
	}
	virtual bool uses_first_material_variant()
	{
		return false;
	}
	virtual bool dies_at_rest()
	{
		return false;
	}
	virtual bool dies_on_surface()
	{
		return false;
	}
	virtual bool dies_on_fog_plane()
	{
		return false;
	}
	// Returns false here. Both overrides test bit 12 of the tag's flags.
	// No caller asks for it, so its purpose is unknown.
	virtual bool has_flag12()
	{
		return false;
	}

	// The next two choose which colors particle_system_set_tint uses. With sampled lighting, they are the light
	// and surface colors. The effect can also supply them directly. The light alone gives its own color and
	// the surface alone half of its color. With both the two are multiplied component by component. With neither the
	// system keeps its color. A child system gets its parent's color in place of the light and white in place of the
	// surface.
	virtual bool uses_light_color()
	{
		return false;
	}
	virtual bool uses_surface_color()
	{
		return false;
	}
	// Returns the size used to compute the location's bounding radius.
	// Sprites use the upper bound of their size function. Particle models use 1.
	virtual real maximum_size()
	{
		return 0.0f;
	}
	virtual void initialize(long tag_index)
	{
	}

	long tag_index;
	s_interface_definition *definition;
};

/* a particle model ('PRTM') */
class c_particle_model_interface : public c_particle_definition_interface
{
public:
	virtual long impact_effect_group();
	virtual long impact_effect_index();
	virtual long death_effect_group();
	virtual long death_effect_index();
	virtual long birth_effect_group();
	virtual long birth_effect_index();
	virtual long particle_system_count();
	virtual s_effect_particle_system_definition *particle_system_at(long index);
	virtual long marker_name_count();
	virtual long const *marker_names();
	virtual long const *shader_reference();
	virtual void render(long particle_system, long particle_location, long stage, long pass);
	virtual bool uses_first_material_variant();
	virtual bool dies_at_rest();
	virtual bool dies_on_surface();
	virtual bool dies_on_fog_plane();
	virtual bool has_flag12();
	virtual bool uses_light_color();
	virtual bool uses_surface_color();
	virtual real maximum_size();
	virtual void initialize(long tag_index);

	s_particle_model_definition *model()
	{
		return (s_particle_model_definition *)definition;
	}
};

/* a particle ('prt3') */
class c_particle_interface : public c_particle_definition_interface
{
public:
	virtual long impact_effect_group();
	virtual long impact_effect_index();
	virtual long death_effect_group();
	virtual long death_effect_index();
	virtual long birth_effect_group();
	virtual long birth_effect_index();
	virtual long particle_system_count();
	virtual s_effect_particle_system_definition *particle_system_at(long index);
	virtual long marker_name_count();
	virtual long const *marker_names();
	virtual long const *shader_reference();
	virtual void render(long particle_system, long particle_location, long stage, long pass);
	virtual bool uses_first_material_variant();
	virtual bool dies_at_rest();
	virtual bool dies_on_surface();
	virtual bool dies_on_fog_plane();
	virtual bool has_flag12();
	virtual bool uses_light_color();
	virtual bool uses_surface_color();
	virtual real maximum_size();
	virtual void initialize(long tag_index);

	s_particle_tag_view *particle()
	{
		return (s_particle_tag_view *)definition;
	}
};

c_particle_model_interface g_particle_model_tag_interface;
c_particle_interface g_particle_tag_interface;

// What a particle model answers. Each method reads a field or a flag of the tag, unless a comment says otherwise.
// A method that ends in _group returns the kind of tag that the matching _index refers to.

// @retail 0x224cf0
long c_particle_model_interface::impact_effect_group()
{
	return model()->impact_effect_group;
}

// @retail 0x224d00
long c_particle_model_interface::impact_effect_index()
{
	return model()->impact_effect_index;
}

// @retail 0x224d10
long c_particle_model_interface::death_effect_group()
{
	return model()->death_effect_group;
}

// @retail 0x224d20
long c_particle_model_interface::death_effect_index()
{
	return model()->death_effect_index;
}

/* Returns NONE, because neither particle type defines a birth effect. */
// @retail 0x224240
long c_particle_model_interface::birth_effect_group()
{
	return NONE;
}

long c_particle_model_interface::birth_effect_index()
{
	return NONE;
}

// @retail 0x224d30
long c_particle_model_interface::particle_system_count()
{
	return model()->particle_system_count;
}

// @retail 0x224d50
long c_particle_model_interface::marker_name_count()
{
	return model()->marker_name_count;
}

// @retail 0x224d60
long const *c_particle_model_interface::marker_names()
{
	return model()->marker_names;
}

/* Returns the shader data (s_material_shader_data) of the render tag that the particle model names.
   Its first long is the tag index of the shader's template. */
// @retail 0x224d70
long const *c_particle_model_interface::shader_reference()
{
	s_particle_model_render_tag *render_tag =
		TAG_GET(s_particle_model_render_tag, model()->render_tag_index);
	return render_tag->data;
}

/* Draws the particle models at one location in the selected shader pass using the supplied system
   and location addresses. */
// @retail 0x224d90
void c_particle_model_interface::render(long particle_system, long particle_location, long stage, long pass)
{
	particle_render_model_pass(definition, particle_system, particle_location, stage, pass);
}

// @retail 0x2242e0
bool c_particle_model_interface::uses_first_material_variant()
{
	return TEST_FIELD_BIT(definition->uses_first_material_variant);
}

// @retail 0x2242f0
bool c_particle_model_interface::dies_at_rest()
{
	return TEST_FIELD_BIT(definition->dies_at_rest);
}

// @retail 0x224300
bool c_particle_model_interface::dies_on_surface()
{
	return TEST_FIELD_BIT(definition->dies_on_surface);
}

// Returns whether the particle dies at the surface of a fog plane. particle_motion_rules asks on such a hit.
// @retail 0x224310
bool c_particle_model_interface::dies_on_fog_plane()
{
	return TEST_FIELD_BIT(definition->dies_on_fog_plane);
}

// @retail 0x224320
bool c_particle_model_interface::has_flag12()
{
	return TEST_FIELD_BIT(definition->flag12);
}

// @retail 0x224330
bool c_particle_model_interface::uses_light_color()
{
	return TEST_FIELD_BIT(definition->uses_light_color);
}

// @retail 0x224340
bool c_particle_model_interface::uses_surface_color()
{
	return TEST_FIELD_BIT(definition->uses_surface_color);
}

// Returns a fixed maximum size of one for particle models, so the emitter scale alone sets their contribution
// to the location's bounding radius. Drawing the mesh still applies its three scale properties.
// @retail 0x224da0
real c_particle_model_interface::maximum_size()
{
	return 1.0f;
}

// Points the interface at another tag.
// @retail 0x2243a0
void c_particle_model_interface::initialize(long new_tag_index)
{
	tag_index = new_tag_index;
	definition = TAG_GET(s_interface_definition, new_tag_index);
}

// What a particle drawn as a sprite answers, in the same way.

long c_particle_interface::impact_effect_group()
{
	return particle()->impact_effect_group;
}

long c_particle_interface::impact_effect_index()
{
	return particle()->impact_effect_index;
}

long c_particle_interface::death_effect_group()
{
	return particle()->death_effect_group;
}

long c_particle_interface::death_effect_index()
{
	return particle()->death_effect_index;
}

long c_particle_interface::birth_effect_group()
{
	return NONE;
}

long c_particle_interface::birth_effect_index()
{
	return NONE;
}

// @retail 0x224250
long c_particle_interface::particle_system_count()
{
	return particle()->particle_system_count;
}

// @retail 0x224280
long c_particle_interface::marker_name_count()
{
	return particle()->marker_name_count;
}

// @retail 0x224290
long const *c_particle_interface::marker_names()
{
	return particle()->marker_names;
}

// @retail 0x2242a0
long const *c_particle_interface::shader_reference()
{
	return particle()->shaders;
}

// Draws the particle sprites at one location in the selected shader pass. The pass also needs the particle tag index.
// @retail 0x2242b0
void c_particle_interface::render(long particle_system, long particle_location, long stage, long pass)
{
	particle_render_sprite_pass(definition, particle_system, particle_location, tag_index, stage, pass);
}

bool c_particle_interface::uses_first_material_variant()
{
	return TEST_FIELD_BIT(definition->uses_first_material_variant);
}

bool c_particle_interface::dies_at_rest()
{
	return TEST_FIELD_BIT(definition->dies_at_rest);
}

bool c_particle_interface::dies_on_surface()
{
	return TEST_FIELD_BIT(definition->dies_on_surface);
}

bool c_particle_interface::dies_on_fog_plane()
{
	return TEST_FIELD_BIT(definition->dies_on_fog_plane);
}

bool c_particle_interface::has_flag12()
{
	return TEST_FIELD_BIT(definition->flag12);
}

bool c_particle_interface::uses_light_color()
{
	return TEST_FIELD_BIT(definition->uses_light_color);
}

bool c_particle_interface::uses_surface_color()
{
	return TEST_FIELD_BIT(definition->uses_surface_color);
}

// Returns the largest size that the tag's size function can give.
// @retail 0x224350
real c_particle_interface::maximum_size()
{
	// The property stores the function as tag data.
	return ((s_function_data *)&particle()->size.function)->get_range_maximum();
}

void c_particle_interface::initialize(long new_tag_index)
{
	tag_index = new_tag_index;
	definition = TAG_GET(s_interface_definition, new_tag_index);
}

// @retail 0x224d40
s_effect_particle_system_definition *c_particle_model_interface::particle_system_at(long index)
{
	return &model()->system_entries[index];
}

// @retail 0x224260
s_effect_particle_system_definition *c_particle_interface::particle_system_at(long index)
{
	return &particle()->system_entries[index];
}
