/* port/graphics/graphics_draw.c: the headless device's drawing calls:
   immediate primitives (begin, the vertex data registers, end) and the
   draws from vertex streams and index lists. Nothing is drawn yet: the
   device keeps the vertex registers and counts what it was given, which
   is what a later backend replaces call by call.

   Each call says above it what its callers rely on: none reads a result. */

#define _GNU_SOURCE
#include <string.h>

#include "graphics.h"

/* D3DDevice_Begin(primitive) and D3DDevice_End(): ten and nine game files
   wrap vertex data calls in them (function_1ee60's lines, the menus'
   quads); begin and end pair up. */
PORT_GFX_EXPORT(D3DDevice_Begin, "_D3DDevice_Begin@4");
void WINAPI port_D3DDevice_Begin(D3DPRIMITIVETYPE primitive)
{
	port_graphics.in_begin = 1;
	port_graphics.primitive = primitive;
	port_graphics.primitives_begun++;
}

PORT_GFX_EXPORT(D3DDevice_End, "_D3DDevice_End@0");
void WINAPI port_D3DDevice_End(void)
{
	port_graphics.in_begin = 0;
}

/* a vertex data register: the position is register 0 and -1 is the
   vertex itself (function_34770 tests for -1); writing the position or
   the vertex ends a vertex */
static void port_vertex_data(int index, float a, float b, float c, float d)
{
	int slot = index < 0 ? 0 : index;
	if (slot < PORT_VERTEX_REGISTERS)
	{
		port_graphics.vertex_registers[slot][0] = a;
		port_graphics.vertex_registers[slot][1] = b;
		port_graphics.vertex_registers[slot][2] = c;
		port_graphics.vertex_registers[slot][3] = d;
	}
	if (index == D3DVSDE_POSITION || index == D3DVSDE_VERTEX)
		port_graphics.vertices++;
}

/* D3DDevice_SetVertexData2f/2s/4f/4ub/Color(index, ...): between begin
   and end (and the game's own push words), a register's two or four
   values. The two-value forms fill the other two with 0 and 1, the colour
   and byte forms are kept as their bytes 0 to 255 (the port's choice: the
   game never reads them back). */
PORT_GFX_EXPORT(D3DDevice_SetVertexData2f, "_D3DDevice_SetVertexData2f@12");
void WINAPI port_D3DDevice_SetVertexData2f(int index, float a, float b)
{
	port_vertex_data(index, a, b, 0.0f, 1.0f);
}

PORT_GFX_EXPORT(D3DDevice_SetVertexData2s, "_D3DDevice_SetVertexData2s@12");
void WINAPI port_D3DDevice_SetVertexData2s(int index, short a, short b)
{
	port_vertex_data(index, (float)a, (float)b, 0.0f, 1.0f);
}

PORT_GFX_EXPORT(D3DDevice_SetVertexData4f, "_D3DDevice_SetVertexData4f@20");
void WINAPI port_D3DDevice_SetVertexData4f(int index, float a, float b, float c, float d)
{
	port_vertex_data(index, a, b, c, d);
}

PORT_GFX_EXPORT(D3DDevice_SetVertexData4ub, "_D3DDevice_SetVertexData4ub@20");
void WINAPI port_D3DDevice_SetVertexData4ub(int index, BYTE a, BYTE b, BYTE c, BYTE d)
{
	port_vertex_data(index, (float)a, (float)b, (float)c, (float)d);
}

/* a colour's bytes in the order D3DCOLOR_ARGB packs them */
PORT_GFX_EXPORT(D3DDevice_SetVertexDataColor, "_D3DDevice_SetVertexDataColor@8");
void WINAPI port_D3DDevice_SetVertexDataColor(int index, D3DCOLOR color)
{
	port_vertex_data(index, (float)((color >> 16) & 0xff), (float)((color >> 8) & 0xff), (float)(color & 0xff),
		(float)(color >> 24));
}

/* D3DDevice_DrawVertices(primitive, start, count) and
   D3DDevice_DrawIndexedVertices(primitive, count, indices): two and three
   game files draw from the streams they set; counted. */
PORT_GFX_EXPORT(D3DDevice_DrawVertices, "_D3DDevice_DrawVertices@12");
void WINAPI port_D3DDevice_DrawVertices(D3DPRIMITIVETYPE primitive, UINT start, UINT count)
{
	(void)primitive;
	(void)start;
	port_graphics.draws++;
	port_graphics.vertices += count;
}

PORT_GFX_EXPORT(D3DDevice_DrawIndexedVertices, "_D3DDevice_DrawIndexedVertices@12");
void WINAPI port_D3DDevice_DrawIndexedVertices(D3DPRIMITIVETYPE primitive, UINT count, void const *indices)
{
	(void)primitive;
	(void)indices;
	port_graphics.draws++;
	port_graphics.vertices += count;
}
