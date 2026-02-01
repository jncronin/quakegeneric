/*
Copyright (C) 1996-1997 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

#include "quakegeneric.h"

#include <assert.h>
#define SDL_MAIN_HANDLED 1
#include <SDL.h>
#include <stdint.h>
#include <gk.h>
#include <_gk_gpu.h>

SDL_Window *window;
SDL_Renderer *renderer;
SDL_Texture *texture;
uint32_t *rgbpixels;
unsigned char pal[768];

#define ARGB(r, g, b, a) (((a) << 24) | ((r) << 16) | ((g) << 8) | (b))

#define KEYBUFFERSIZE	32
static int keybuffer[KEYBUFFERSIZE];  // circular key buffer
static int keybuffer_len;  // number of keys in the buffer
static int keybuffer_start;  // index of next item to be read

static int mouse_x, mouse_y;
static float joy_axes[QUAKEGENERIC_JOY_MAX_AXES] = { 0 };
static SDL_Joystick *joystick;

void QG_Init(void)
{
	SDL_Init(SDL_INIT_EVERYTHING);

	SDL_SetRelativeMouseMode(SDL_TRUE);

	keybuffer_len = 0;
	keybuffer_start = 0;
	mouse_x = mouse_y = 0;
	memset(joy_axes, 0, sizeof(joy_axes));

    if (SDL_NumJoysticks() != 0) {
		joystick = SDL_JoystickOpen(0);
	} else {
		joystick = NULL;
	}
}

static int ConvertToQuakeButton(unsigned char button)
{
	int qbutton;

	switch (button)
	{
		case 1:
			qbutton = K_MOUSE1;
			break;
		case 2:
			qbutton = K_MOUSE3;
			break;
		case 3:
			qbutton = K_MOUSE2;
			break;
		default:
			qbutton = -1;
			break;
	}
	return qbutton;
}

static int ConvertToQuakeKey(unsigned int key)
{
	int qkey;

	switch (key)
	{
		case SDLK_TAB:
			qkey = K_TAB;
			break;
		case SDLK_RETURN:
			qkey = K_ENTER;
			break;
		case SDLK_ESCAPE:
			qkey = K_ESCAPE;
			break;
		case SDLK_SPACE:
			qkey = K_SPACE;
			break;
		case SDLK_BACKSPACE:
			qkey = K_BACKSPACE;
			break;
		case SDLK_UP:
			qkey = K_UPARROW;
			break;
		case SDLK_DOWN:
			qkey = K_DOWNARROW;
			break;
		case SDLK_LEFT:
			qkey = K_LEFTARROW;
			break;
		case SDLK_RIGHT:
			qkey = K_RIGHTARROW;
			break;
		case SDLK_LALT:
		case SDLK_RALT:
			qkey = K_ALT;
			break;
		case SDLK_LCTRL:
		case SDLK_RCTRL:
			qkey = K_CTRL;
			break;
		case SDLK_LSHIFT:
		case SDLK_RSHIFT:
			qkey = K_SHIFT;
			break;
		case SDLK_F1:
			qkey = K_F1;
			break;
		case SDLK_F2:
			qkey = K_F2;
			break;
		case SDLK_F3:
			qkey = K_F3;
			break;
		case SDLK_F4:
			qkey = K_F4;
			break;
		case SDLK_F5:
			qkey = K_F5;
			break;
		case SDLK_F6:
			qkey = K_F6;
			break;
		case SDLK_F7:
			qkey = K_F7;
			break;
		case SDLK_F8:
			qkey = K_F8;
			break;
		case SDLK_F9:
			qkey = K_F9;
			break;
		case SDLK_F10:
			qkey = K_F10;
			break;
		case SDLK_F11:
			qkey = K_F11;
			break;
		case SDLK_F12:
			qkey = K_F12;
			break;
		case SDLK_INSERT:
			qkey = K_INS;
			break;
		case SDLK_DELETE:
			qkey = K_DEL;
			break;
		case SDLK_PAGEDOWN:
			qkey = K_PGDN;
			break;
		case SDLK_PAGEUP:
			qkey = K_PGUP;
			break;
		case SDLK_HOME:
			qkey = K_HOME;
			break;
		case SDLK_END:
			qkey = K_END;
			break;
		case SDLK_PAUSE:
			qkey = K_PAUSE;
			break;
		default:
			qkey = tolower(key);
			break;

		/*
		 * Not yet converted:
		 *   K_JOY*
		 *   K_AUX*
		 */
	}

	return qkey;
}

static int KeyPop(int *down, int *key)
{
	if (keybuffer_len == 0)
		return 0; // underflow

	*key = keybuffer[keybuffer_start];
	*down = *key < 0;
	if (*key < 0)
		*key = -*key;
	keybuffer_start = (keybuffer_start + 1) % KEYBUFFERSIZE;
	keybuffer_len--;

	return 1;
}

static int KeyPush(int down, int key)
{
	if (keybuffer_len == KEYBUFFERSIZE)
		return 0; // overflow
	assert(key > 0);
	if (down) {
		key = -key;
	}
	keybuffer[(keybuffer_start + keybuffer_len) % KEYBUFFERSIZE] = key;
	keybuffer_len++;

	return 1;
}

int QG_GetKey(int *down, int *key)
{
	return KeyPop(down, key);
}

void QG_GetJoyAxes(float *axes)
{
	// needs to be -1.0f, 1.0f
	int x, y, r, u;
#if __GAMEKID__ >= 4
	GK_GetJoystickAxes(&x, &y);
	GK_GetJoystickBAxes(&r, &u);
	joy_axes[QUAKEGENERIC_JOY_AXIS_X] = (float)x / 32768.0f;
	joy_axes[QUAKEGENERIC_JOY_AXIS_Y] = (float)y / 32768.0f;
	joy_axes[QUAKEGENERIC_JOY_AXIS_R] = (float)r / 32768.0f;
	joy_axes[QUAKEGENERIC_JOY_AXIS_U] = (float)u / 32768.0f;
#else
	GK_GetJoystickAxes(&x, &y);
	GK_GetTiltAxes(&r, &u);
	joy_axes[QUAKEGENERIC_JOY_AXIS_X] = (float)x / 32768.0f;
	joy_axes[QUAKEGENERIC_JOY_AXIS_Y] = (float)-y / 32768.0f;
	joy_axes[QUAKEGENERIC_JOY_AXIS_R] = (float)r / 32768.0f;
	joy_axes[QUAKEGENERIC_JOY_AXIS_U] = (float)u / 32768.0f;
#endif
	memcpy(axes, joy_axes, sizeof(joy_axes));
}

void QG_GetMouseMove(int *x, int *y)
{
	*x = mouse_x;
	*y = mouse_y;

	mouse_x = mouse_y = 0;
}

void QG_Quit(void)
{
	if (window) SDL_DestroyWindow(window);
	if (renderer) SDL_DestroyRenderer(renderer);
	if (texture) SDL_DestroyTexture(texture);
	if (rgbpixels) free(rgbpixels);
	if (joystick != NULL) SDL_JoystickClose(joystick);
	SDL_Quit();
}

void QG_DrawFrame(void *pixels)
{
	struct gpu_message gmsgs[4];
	gmsgs[0].dest_addr = (uint32_t)(uintptr_t)pixels;
	gmsgs[0].dx = 0;
	gmsgs[0].dy = 0;
	gmsgs[0].dest_pf = GK_PIXELFORMAT_L8;
	gmsgs[0].dw = QUAKEGENERIC_RES_X;
	gmsgs[0].dh = QUAKEGENERIC_RES_Y;
	gmsgs[0].dp = QUAKEGENERIC_RES_X;
	gmsgs[0].type = CleanCache;
	gmsgs[1].dest_addr = 0;
	gmsgs[1].dest_pf = 0;
	gmsgs[1].dw = 0;
	gmsgs[1].dh = 0;
	gmsgs[1].dx = 0;
	gmsgs[1].dy = 0;
	gmsgs[1].dp = 0;
	gmsgs[1].sx = 0;
	gmsgs[1].sy = 0;
	gmsgs[1].w = QUAKEGENERIC_RES_X;
	gmsgs[1].h = QUAKEGENERIC_RES_Y;
	gmsgs[1].sp = QUAKEGENERIC_RES_X;
	gmsgs[1].src_addr_color = (uint32_t)(uintptr_t)pixels;
	gmsgs[1].src_pf = GK_PIXELFORMAT_L8;
	gmsgs[1].type = BlitImageNoBlend;
	gmsgs[2].dest_addr = 0;
	gmsgs[2].src_addr_color = 0;
	gmsgs[2].type = FlipBuffers;
	gmsgs[3].dest_addr = 0;
	gmsgs[3].type = SignalThread;
	GK_GPUEnqueueMessages(gmsgs, 4);
}

void QG_SetPalette(unsigned char palette[768])
{
	// build an argb palette
	static uint32_t ap[256];
	for(int i = 0; i < 256; i++)
	{
		ap[i] = ARGB(palette[i * 3], palette[i * 3 + 1], palette[i * 3 + 2], 255);
	}
	struct gpu_message gmsgs[2];
	gmsgs[0].src_addr_color = (uint32_t)(uintptr_t)ap;
	gmsgs[0].w = 256;
	gmsgs[0].type = SetBlitPalette;
	gmsgs[1].dest_addr = 0;
	gmsgs[1].type = SignalThread;
	GK_GPUEnqueueMessages(gmsgs, 1);
}

int main(int argc, char *argv[])
{
	uint64_t oldtime, newtime;
	int running = 1;
	int button;

	QG_Create(argc, argv);

	oldtime = GK_GetCurUs();
	while (running)
	{
		// poll events
		SDL_Event event;
		while (SDL_PollEvent(&event))
		{
			switch (event.type)
			{
				case SDL_QUIT:
					running = 0;
					break;
				case SDL_KEYDOWN:
				case SDL_KEYUP:
					(void) KeyPush((event.type == SDL_KEYDOWN), ConvertToQuakeKey(event.key.keysym.sym));
					break;
				case SDL_MOUSEMOTION:
					mouse_x += event.motion.xrel;
					mouse_y += event.motion.yrel;
					break;
				case SDL_MOUSEBUTTONDOWN:
				case SDL_MOUSEBUTTONUP:
					button = ConvertToQuakeButton(event.button.button);
					if (button != -1) {
						(void) KeyPush((event.type == SDL_MOUSEBUTTONDOWN), button);
					}
					break;
				case SDL_MOUSEWHEEL:
					if (event.wheel.y > 0)
					{
						(void) KeyPush(1, K_MWHEELUP);
						(void) KeyPush(0, K_MWHEELUP);
					}
					else if (event.wheel.y < 0)
					{
						(void) KeyPush(1, K_MWHEELDOWN);
						(void) KeyPush(0, K_MWHEELDOWN);
					}
					break;
				case SDL_JOYAXISMOTION:
					if (event.jaxis.axis < QUAKEGENERIC_JOY_MAX_AXES) {
						joy_axes[event.jaxis.axis] = event.jaxis.value / 32767.0f;
					}
					break;

				case SDL_JOYBUTTONDOWN:
				case SDL_JOYBUTTONUP:
					button = event.jbutton.button + ((event.jbutton.button < 4) ? K_JOY1 : K_AUX1);
					(void) KeyPush((event.type == SDL_JOYBUTTONDOWN), button);
					break;
			}
		}

		// Run the frame at the correct duration.
		newtime = GK_GetCurUs();
		double tick_time = (double)(newtime - oldtime)/1000000.0;
		QG_Tick(tick_time);
		oldtime = newtime;
	}

	return 0;
}

#include "quakedef.h"

qboolean SNDDMA_Init(void)
{
	int ret = GK_AudioSetModeEx(2, 16, 22050, 4096, 1);
	if(ret == 0)
	{
		size_t buflen;

		shm = &sn;
		GK_AudioQueueBuffer(NULL, (void **)&shm->buffer);
		
		GK_AudioGetBufferPos(NULL, NULL, &buflen, NULL, (int *)&shm->channels, (int *)&shm->samplebits,
			(int *)&shm->speed);
		shm->samples = buflen / (shm->samplebits / 8);
		shm->submission_chunk = 1;
		shm->samplepos = 0;
		shm->splitbuffer = 0;

		//fprintf(stderr, "init: samples: %d, channels: %d, samplebits: %d, speed: %d\n",
		//	shm->samples, shm->channels, shm->samplebits, shm->speed);

		GK_AudioEnable(1);

		return true;
	}
	return false;
}

int SNDDMA_GetDMAPos(void)
{
	size_t pos_bytes;
	GK_AudioGetBufferPos(NULL, NULL, NULL, &pos_bytes, NULL, NULL, NULL);
	shm->samplepos = (int)pos_bytes / (shm->samplebits / 8);
	//fprintf(stderr, "dmapos: %d\n", shm->samplepos);
	return shm->samplepos;
}

void SNDDMA_Shutdown(void)
{
	GK_AudioEnable(0);
}

void SNDDMA_Submit(void)
{
}

#include "include/nogg.h"

static int cur_track = -1;
qboolean is_playing = false;
qboolean is_looping = false;
vorbis_t *vctx = NULL;


int CDAudio_Init(void)
{
	fprintf(stderr, "CDAudio_Init\n");
	return 0;
}

void CDAudio_Play(byte track, qboolean looping)
{
	fprintf(stderr, "CDAudio_Play(%u, %u)\n", (unsigned int)track, (unsigned int)looping);
	if(track == cur_track)
	{
		is_playing = true;
		is_looping = looping;
		return;
	}

	if(vctx)
	{
		vorbis_close(vctx);
		vctx = NULL;
		is_playing = false;
	}
	if(is_playing)
	{
		is_playing = false;
	}

	// load id1/music/track%d.ogg
	char fname[256];
	snprintf(fname, 255, "id1/music/track%02u.ogg", (unsigned int)track);
	fname[255] = 0;

	vorbis_error_t verr;
	vctx = vorbis_open_file(fname, VORBIS_OPTION_READ_INT16_ONLY, &verr);
	if(!vctx)
	{
		fprintf(stderr, "CDAudio_Play: couldn't open %s: %d\n", fname, (int)verr);
		return;
	}

	is_playing = true;
	is_looping = looping;
	cur_track = track;

	fprintf(stderr, "CDAudio_Play: loaded %s\n", fname);
}

void CDAudio_Stop(void)
{
	fprintf(stderr, "CDAudio_Stop\n");
	is_playing = false;
	// TODO
}

void CDAudio_Pause(void)
{
	fprintf(stderr, "CDAudio_Pause\n");
	is_playing = false;
	// TODO
}

void CDAudio_Resume(void)
{
	fprintf(stderr, "CDAudio_Resume\n");
	// TODO
}

void CDAudio_Shutdown(void)
{
	fprintf(stderr, "CDAudio_Shutdown\n");

	if(vctx)
	{
		vorbis_close(vctx);
		vctx = NULL;
		is_playing = false;
	}
}

void CDAudio_Update(void)
{
	//fprintf(stderr, "CDAudio_Update\n");
}

// aim to keep the same as PAINTBUFFER_SIZE for efficiency
#define nsamps 512
/* called to output "count" stereo samples of cd audio at the shm->speed sample rate into
	outbuf.  Need to volume adjust and then "mix" with outbuf (i.e. just add to it) */
void CD_PaintChannelFrom16 (int count, portable_samplepair_t *outbuf)
{
	static int16_t vbuf[nsamps * 2 * 4];	// 2 channels, expect scaling 44100/11025 = 4

	if(!is_playing)
		return;
	if(!vctx)
		return;

	int outp = 0;
	int rate = vorbis_rate(vctx);
	int skip = rate / shm->speed;
	if(skip == 0) skip = 1;
	int chan = vorbis_channels(vctx);

	while(count > 0)
	{
		int to_read = count * chan * skip;
		if(to_read > nsamps*2*4)
		{
			to_read = nsamps*2*4;
		}
		//fprintf(stderr, "count: %d, chan: %d, skip: %d, to_read: %d\n", count, chan, skip, to_read);
		vorbis_error_t verr = VORBIS_NO_ERROR;
		// vorbis_read_int16() expects (and returns) len in terms of multiples of stereo samples
		int nread = vorbis_read_int16(vctx, vbuf, to_read/chan, &verr);
		for(int i = 0; i < nread*chan; i += (skip * chan), outp++, count--)
		{
			if(!count) break;
			
			int lchan = (int)vbuf[i];
			int rchan = chan >= 2 ? (int)vbuf[i+1] : lchan;

			lchan *= 2;
			rchan *= 2;

			// attenuate the sound effects a little
			outbuf[outp].left = (outbuf[outp].left * 10 + lchan * 16) / 16;
			outbuf[outp].right = (outbuf[outp].right * 10 + rchan * 16) / 16;
		}
		if(verr == VORBIS_ERROR_STREAM_END)
		{
			if(is_looping)
				vorbis_seek(vctx, 0);
			else
			{
				is_playing = false;
				return;
			}
		}
		else if(verr != VORBIS_NO_ERROR)
		{
			fprintf(stderr, "nogg: error %d\n", (int)verr);
		}
	}
}
