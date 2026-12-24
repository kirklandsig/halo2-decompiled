/* port/graphics/gamma_test.cpp: the gamma ramp the game sends
   (frame_apply_parameters: one curve for the three colours, sent when a level's fog
   asks for another gamma than the last) changes the picture that is shown,
   not the back buffer's memory. Three grey bands and a coloured one are
   cleared into each frame; the ramp of gamma 0.9 is set before the second
   frame and before the 64th, and the straight one before those after them
   (the ramps are kept by the frame's number, 64 of them). test.py's runner names the
   frame by HALO2_PORT_FRAME_NUMBER and holds the frame file and the
   window's frame against the "shown" lines. The check here: the front
   buffer's memory after the Swap holds the colours as drawn. */
#include <xtl.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

extern "C" void __cdecl port_vulkan_end(void);

enum { WIDTH = 640, HEIGHT = 480, FRAMES = 64 };

int main()
{
	D3DPRESENT_PARAMETERS parameters;
	static DWORD const colors[4] = { 0xff404040, 0xff808080, 0xffc0c0c0, 0xff2080e0 };
	void *device = NULL;
	D3DSurface *back = NULL, *depth = NULL;
	D3DVIEWPORT8 whole = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
	unsigned failures = 0;
	memset(&parameters, 0, sizeof(parameters));
	parameters.FullScreen_RefreshRateInHz = 60;
	parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
	parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
	parameters.EnableAutoDepthStencil = true;
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.BackBufferWidth = WIDTH;
	parameters.BackBufferHeight = HEIGHT;
	parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL gamma no device\n");
		return 1;
	}
	D3DDevice_GetDepthStencilSurface(&depth);
	for (int frame = 1; frame <= FRAMES; frame++)
	{
		D3DGAMMARAMP ramp;
		D3DLOCKED_RECT locked;
		D3DSurface *front = NULL;
		float const gamma = frame == 2 || frame == FRAMES ? 0.9f : 1.0f;
		bool const told = frame <= 3 || frame == FRAMES;
		for (long i = 0; i < 256; i++)
			ramp.red[i] = ramp.green[i] = ramp.blue[i] = (BYTE)(long)(pow(i * (1.0f / 255.0f), gamma) * 255.0f);
		/* (no ramp was sent before the first frame: the colours as they are) */
		if (frame > 1)
			D3DDevice_SetGammaRamp(D3DSGR_IMMEDIATE, &ramp);
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		D3DDevice_SetRenderTarget(back, depth);
		D3DDevice_SetViewport(&whole);
		D3DDevice_Clear(0, NULL, 0xf3, 0xff000000, 1.0f, 0);
		if (told)
			printf("shown %d", frame);
		for (int band = 0; band < 4; band++)
		{
			D3DVIEWPORT8 const part = { band * 160, 0, 160, HEIGHT, 0.0f, 1.0f };
			DWORD const c = colors[band];
			D3DDevice_SetViewport(&part);
			D3DDevice_Clear(0, NULL, 0xf0, c, 1.0f, 0);
			if (told)
				printf(" %06lx", frame == 1 ? (unsigned long)c & 0xffffff : (unsigned long)ramp.red[c >> 16 & 255] << 16 |
				(unsigned long)ramp.green[c >> 8 & 255] << 8 | ramp.blue[c & 255]);
		}
		if (told)
			printf("\n");
		D3DResource_Release(back);
		D3DDevice_Swap(0);
		D3DDevice_GetBackBuffer(-1, D3DBACKBUFFER_TYPE_MONO, &front);
		D3DSurface_LockRect(front, &locked, NULL, 0);
		for (int band = 0; band < 4; band++)
		{
			DWORD const held = *(DWORD const *)((BYTE const *)locked.pBits + 100 * locked.Pitch + 4 * (band * 160 + 80));
			bool const good = (held & 0xffffff) == (colors[band] & 0xffffff);
			failures += !good;
			if (told || !good)
				printf("%s gamma frame %d: the memory's band %d holds %06lx\n", good ? "PASS" : "FAIL", frame, band,
				(unsigned long)held & 0xffffff);
		}
		D3DSurface_UnlockRect(front);
		D3DResource_Release(front);
	}
	/* two more frames, so the window has been handed the last */
	D3DDevice_Swap(0);
	D3DDevice_Swap(0);
	D3DResource_Release(depth);
	printf("done %u failures\n", failures);
	port_vulkan_end();                   /* (as test.h's test_end) */
	return failures != 0;
}
