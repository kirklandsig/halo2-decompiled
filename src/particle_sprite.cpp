// Draws one particle as a sprite: a quad with an animated bitmap.

#include "base_definitions.h"
#include "real_math_types.h"
#include <stddef.h>

// @flags /O2 /arch:SSE /Gr

struct s_tag_data { long size; byte *address; };
struct s_particle_property
{
	short input_index, range_index;
	word modifier;
	short modifier_index;
	s_tag_data function;
};
struct s_particle_value_cache
{
	real values[17];
	dword mask;
	void *field_48;
	void *field_4c;
	void const *field_50;

	void particle_inputs_ensure(dword mask);
};
union s_draw_sprite_uv { box2f bounds; real values[4]; };
// The part of a particle tag that a sprite is drawn from. The flags read here are: 2 and 4 flip half of the
// particles left to right and top to bottom, 8 ends the animation at the last frame instead of the first,
// 0x10 gives each particle a random sequence, 0x20 does not blend between frames, 0x180 (either bit) tints
// with the particle's color, 0x2000 adds a quarter turn, 0x10000 takes the texture bounds and the quad from
// the tag.
struct s_draw_sprite_definition
{
	dword flags;
	byte field_4[4];
	short first_sequence, sequence_count;
	byte field_c[0x1c-0xc];
	s_particle_property color, alpha, size, angle, frame;
	byte field_6c[0x98-0x6c];
	dword input_mask;
	s_draw_sprite_uv geometry;
	box2f bounds;
};
struct s_draw_sprite_seed
{
	byte field_0[0x14];
	word horizontal_flip_seed, sequence_seed;
	byte field_18[0x3c-0x18];
	dword color;
};
struct s_draw_sprite_frame
{
	byte field_0[8];
	box2f bounds;
	point2f pivot;
};
struct s_draw_sprite_sequence
{
	byte field_0[0x34];
	long count;
	s_draw_sprite_frame const *frames;
};
struct s_draw_sprite_bitmap
{
	short type;
	byte field_2[0x3c-2];
	long count;
	s_draw_sprite_sequence const *sequences;
};
struct s_draw_sprite_context
{
	s_draw_sprite_definition const *definition;
	s_draw_sprite_bitmap const *bitmap;
	s_draw_sprite_sequence const *sequence;
	real width;
};
typedef char check_draw_sprite_mask[offsetof(s_draw_sprite_definition, input_mask)==0x98?1:-1];
typedef char check_draw_sprite_frame[sizeof(s_draw_sprite_frame)==0x20?1:-1];

real particle_evaluate_scalar_property(s_particle_property const *, real const *);
void particle_evaluate_color_property(s_particle_property const *, real const *, color3f *);
color3f *unpack_color3f(dword, color3f *);
dword __cdecl pack_color4f(color4f const *);
long real_floored_to_long(real);
void effect_sprite_draw_quad(point3f *,point3f *,real,real,dword,real,real *,real *,real *);

// Bit 0 flips left to right, bit 1 top to bottom.
PRIVATE inline long sprite_flip(s_draw_sprite_definition const *definition,s_draw_sprite_seed const *seed)
{
	long flip=(definition->flags&2) && (seed->horizontal_flip_seed&1)?1:0;
	if((definition->flags&4) && (seed->sequence_seed&1)) flip|=2;
	else flip&=~2;
	return flip;
}
PRIVATE inline real box2f_width(box2f const *bounds)
{
	return bounds->x1-bounds->x0;
}
PRIVATE inline real box2f_height(box2f const *bounds)
{
	return bounds->y1-bounds->y0;
}
PRIVATE inline real interpolate_linear(real a,real b,real t)
{
	return (1.0f-t)*a+b*t;
}

// Writes the corner and the size of the bounds. A flipped side starts at its far end and has a negative size.
PRIVATE inline void particle_sprite_encode_uv(box2f const *bounds,long flip,real *out)
{
	real dy=(flip&2)?bounds->y0-bounds->y1:bounds->y1-bounds->y0;
	real dx=(flip&1)?bounds->x0-bounds->x1:bounds->x1-bounds->x0;
	real y=(flip&2)?bounds->y1:bounds->y0;
	real x=(flip&1)?bounds->x1:bounds->x0;
	out[0]=x; out[1]=y; out[2]=dx; out[3]=dy;
}

// Works out the color, size, angle and animation frame of a particle and submits its quad. The proportions
// and pivot follow the animation. Only the shorter axis of the next frame changes the aspect ratio
// during blending. For a square next frame the code adjusts the horizontal axis.
// @retail 0x224550
void __stdcall particle_on_sprite_draw(s_draw_sprite_seed const *seed,s_particle_value_cache *values,
	point3f *position,point3f *direction,real scale,color4f const *color,s_draw_sprite_context *context)
{
	real blend=0.0f;
	s_draw_sprite_definition const *definition=context->definition;
	values->particle_inputs_ensure(definition->input_mask&0xf80f);
	real angle=particle_evaluate_scalar_property(&definition->angle,values->values)*6.2831854820251465f;
	color4f tint;
	particle_evaluate_color_property(&definition->color,values->values,(color3f *)&tint.red);
	tint.alpha=particle_evaluate_scalar_property(&definition->alpha,values->values)*color->alpha;
	if(definition->flags&0x180)
	{
		// The color is doubled, so that a middle grey changes nothing.
		color3f seed_color;
		unpack_color3f(seed->color,&seed_color);
		tint.red=seed_color.red*tint.red*2.0f;
		tint.green=seed_color.green*tint.green*2.0f;
		tint.blue=seed_color.blue*tint.blue*2.0f;
	}
	tint.red=color->red*tint.red;
	tint.green=color->green*tint.green;
	tint.blue=color->blue*tint.blue;
	real *components=&tint.alpha;
	// A while loop, to match the original's code.
	long channel=0;
	while(channel<4)
	{
		if(components[channel]<0.0f) components[channel]=0.0f;
		else if(components[channel]>1.0f) components[channel]=1.0f;
		++channel;
	}
	dword packed=pack_color4f(&tint);
	s_draw_sprite_uv geometry;
	s_draw_sprite_uv uv_a,uv_b;
	if(definition->flags&0x10000)
	{
		uv_a.bounds=definition->bounds;
		geometry=definition->geometry;
		particle_sprite_encode_uv(&uv_a.bounds,sprite_flip(definition,seed),uv_a.values);
		uv_b=uv_a;
	}
	else
	{
		s_draw_sprite_bitmap const *bitmap=context->bitmap;
		uv_a.bounds.x0=0.0f; uv_a.bounds.x1=1.0f; uv_a.bounds.y0=0.0f; uv_a.bounds.y1=1.0f;
		box2f bounds_b;
		bounds_b.x0=0.0f; bounds_b.x1=1.0f; bounds_b.y0=0.0f; bounds_b.y1=1.0f;
		point2f pivot={0.5f,0.5f};
		if(bitmap && bitmap->type==3)
		{
			if(definition->flags&0x10)
			{
				long count=definition->sequence_count<1?1:definition->sequence_count;
				long index=seed->sequence_seed%count+definition->first_sequence;
				if(index<0) index=0; else if(index>bitmap->count-1) index=bitmap->count-1;
				context->sequence=&bitmap->sequences[index];
			}
			if(context->sequence)
			{
				long intervals=context->sequence->count;
				if(definition->flags&8)
					intervals--;
				if(context->sequence->count>0)
				{
					real frame=particle_evaluate_scalar_property(&definition->frame,values->values)*(real)intervals;
					long index=real_floored_to_long(frame);
					s_draw_sprite_frame const *first=&context->sequence->frames[index%context->sequence->count];
					s_draw_sprite_frame const *next=&context->sequence->frames[(index+1)%context->sequence->count];
					if(!(definition->flags&0x20)) blend=frame-(real)index;
					uv_a.bounds=first->bounds; bounds_b=next->bounds;
					pivot.x=interpolate_linear(first->pivot.x,next->pivot.x,blend);
					pivot.y=interpolate_linear(first->pivot.y,next->pivot.y,blend);
				}
			}
		}
		real inv_ax=1.0f/box2f_width(&uv_a.bounds),inv_ay=1.0f/box2f_height(&uv_a.bounds),inv_bx=1.0f/box2f_width(&bounds_b),inv_by=1.0f/box2f_height(&bounds_b);
		real aspect_x=1.0f,aspect_y=1.0f;
		long flip=sprite_flip(definition,seed);
		if(box2f_width(&uv_a.bounds)>box2f_height(&uv_a.bounds)) aspect_y=box2f_height(&uv_a.bounds)*inv_ax; else aspect_x=box2f_width(&uv_a.bounds)*inv_ay;
		if(box2f_width(&bounds_b)>box2f_height(&bounds_b)) aspect_y=interpolate_linear(aspect_y,box2f_height(&bounds_b)*inv_bx,blend);
		else aspect_x=interpolate_linear(aspect_x,box2f_width(&bounds_b)*inv_by,blend);
		real inv_x=interpolate_linear(inv_ax,inv_bx,blend);
		real inv_y=interpolate_linear(inv_ay,inv_by,blend);
		real width=context->width*aspect_x;
		particle_sprite_encode_uv(&uv_a.bounds,flip,uv_a.values); particle_sprite_encode_uv(&bounds_b,flip,uv_b.values);
		real x=inv_x*pivot.x*2.0f-1.0f,y=inv_y*pivot.y*2.0f-1.0f;
		real x0=(-1.0f-x)*width, y0=(-1.0f-y)*aspect_y;
		real x1=(1.0f-x)*width, y1=(1.0f-y)*aspect_y;
		geometry.values[0]=x0; geometry.values[1]=y0; geometry.values[2]=x1-x0; geometry.values[3]=y1-y0;
	}
	if(definition->flags&0x2000) angle+=1.5707963705062866f;
	effect_sprite_draw_quad(position,direction,particle_evaluate_scalar_property(&definition->size,values->values)*scale,
		angle,packed,blend,uv_a.values,uv_b.values,geometry.values);
}
