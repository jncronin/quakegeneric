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
static float joy_axes[QUAKEGENERIC_JOY_MAX_AXES];
static SDL_Joystick *joystick;

void QG_Init(void)
{
	SDL_Init(SDL_INIT_EVERYTHING);
	window = SDL_CreateWindow("Quake", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, QUAKEGENERIC_RES_X, QUAKEGENERIC_RES_Y, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_MAXIMIZED);
	SDL_SetWindowMinimumSize(window, QUAKEGENERIC_RES_X, QUAKEGENERIC_RES_Y);
	renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE | SDL_RENDERER_PRESENTVSYNC);
	SDL_RenderSetLogicalSize(renderer, QUAKEGENERIC_RES_X, QUAKEGENERIC_RES_Y);
	texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, QUAKEGENERIC_RES_X, QUAKEGENERIC_RES_Y);
	rgbpixels = malloc(QUAKEGENERIC_RES_X * QUAKEGENERIC_RES_Y * sizeof(uint32_t));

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
	// convert pixels
	for (int i = 0; i < QUAKEGENERIC_RES_X * QUAKEGENERIC_RES_Y; i++)
	{
		uint8_t pixel = ((uint8_t *)pixels)[i];
		uint8_t *entry = &((uint8_t *)pal)[pixel * 3];
		rgbpixels[i] = ARGB(*(entry), *(entry + 1), *(entry + 2), 255);
	}

	// blit
	SDL_UpdateTexture(texture, NULL, rgbpixels, QUAKEGENERIC_RES_X * sizeof(uint32_t));
	SDL_RenderClear(renderer);
	SDL_RenderCopy(renderer, texture, NULL, NULL);
	SDL_RenderPresent(renderer);
}

void QG_SetPalette(unsigned char palette[768])
{
	SDL_memcpy(pal, palette, 768);
}

int main(int argc, char *argv[])
{
	double oldtime, newtime;
	int running = 1;
	int button;

	QG_Create(argc, argv);

	oldtime = (double)SDL_GetPerformanceCounter() / SDL_GetPerformanceFrequency() - 0.1;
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
		newtime = (double)SDL_GetPerformanceCounter() / SDL_GetPerformanceFrequency();
		QG_Tick(newtime - oldtime);
		oldtime = newtime;
	}

	return 0;
}

#include "quakedef.h"
static Uint64 snd_start;
static Uint64 samples_to_submit = 0;
static Uint64 n_samps_submitted = 0;

qboolean SNDDMA_Init(void)
{
	SDL_AudioSpec want, got;
	int sdl_ret;

	memset(&want, 0, sizeof(want));
	want.callback = NULL;
	want.channels = 2;
	want.format = AUDIO_S16SYS;
	want.freq = 11025;
	want.samples = 512;


	sdl_ret = SDL_OpenAudio(&want, &got);
	if(sdl_ret == 0)
	{
		shm = &sn;
		shm->buffer = malloc(got.size);
		shm->channels = got.channels;
		shm->samplebits = SDL_AUDIO_BITSIZE(got.format);
		shm->samplepos = 0;
		shm->samples = got.size / (shm->samplebits / 8);
		shm->submission_chunk = 1;
		shm->splitbuffer = 0;
		shm->speed = got.freq;

		//fprintf(stderr, "init: buffer size: %u, samples: %u\n", got.size, shm->samples);

		snd_start = SDL_GetPerformanceCounter();
		SDL_PauseAudio(0);

		return 1;
	}
	return 0;
}

/* This needs to return the current playback position in a sound ring buffer in terms of
	mono samples.
   SDL doesn't provide a direct way to get this, but does let us know how many queued
    bytes are still waiting to be played.  Therefore by knowning the total number of
	samples we have submitted, we can calculate how many have actually been played and
	then mod this by the buffer size (in samples). */
int SNDDMA_GetDMAPos(void)
{
	Uint64 samples_pending = SDL_GetQueuedAudioSize(1) / (shm->samplebits/2);
	Uint64 processed_samples = n_samps_submitted - samples_pending;

	shm->samplepos = processed_samples % shm->samples;

	//fprintf(stderr, "diff: %lu, freq: %lu, samplepos: %d\n", diff,
	//	SDL_GetPerformanceFrequency(),
	//	shm->samplepos);

	return shm->samplepos;
}

void SNDDMA_Shutdown(void)
{
	if(shm)
	{
		SDL_CloseAudio();
	}
}

/* This is called every frame.  shm->samples points to a ring buffer which QG keeps filling.  We
	need to submit samples from this buffer to SDL however it is not clear exactly how much has
	been written to the buffer in the meantime.  Instead, we submit however many samples _should_
	have been filled in the preceeding frame. */
void SNDDMA_Submit(void)
{
	//fprintf(stderr, "queue: %u, samples_to_submit: %lu\n", shm->samples * shm->samplebits/8, samples_to_submit);

	static Uint64 last_time = 0;
	if(last_time == 0)
	{
		last_time = SDL_GetPerformanceCounter();
		return;
	}
	Uint64 now_time = SDL_GetPerformanceCounter();

	double telapsed = (double)(now_time - last_time) / (double)SDL_GetPerformanceFrequency();
	unsigned int n_samps = (unsigned int)(telapsed * (double)shm->speed * (double)shm->channels);
	last_time = now_time;

	unsigned int buf_samp_ptr = (unsigned int)(n_samps_submitted % shm->samples);
	if(n_samps > shm->samples)
		n_samps = shm->samples;

	unsigned int n_samps_1 = (shm->samples - buf_samp_ptr) > n_samps ? n_samps : (shm->samples - buf_samp_ptr);
	unsigned int n_samps_2 = n_samps - n_samps_1;

	SDL_QueueAudio(1, &shm->buffer[buf_samp_ptr * shm->samplebits/8], n_samps_1 * shm->samplebits/8);
	if(n_samps_2)
	{
		SDL_QueueAudio(1, shm->buffer, n_samps_2 * shm->samplebits/8);
	}

	//fprintf(stderr, "queue %u at %u (telapsed = %f)\n", n_samps, buf_samp_ptr, telapsed);

	n_samps_submitted += (Uint64)n_samps;
	//fprintf(stderr, "total queued: %u\n", SDL_GetQueuedAudioSize(1));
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
		int nread = vorbis_read_int16(vctx, vbuf, to_read, &verr);
		for(int i = 0; i < nread; i += (skip * chan), outp++, count--)
		{
			if(!count) break;
			
			int lchan = (int)vbuf[i];
			int rchan = chan >= 2 ? (int)vbuf[i+1] : lchan;

			//lchan *= 4;
			//rchan *= 4;

			//outbuf[outp].left += lchan;
			//outbuf[outp].right += rchan;

			outbuf[outp].left = lchan *2;
			outbuf[outp].right = rchan *2;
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
