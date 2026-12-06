//
// main.cpp
//
////// BEGIN LICENSE NOTICE//////
//
//Atari 2600 Emulator (6502 + TIA + RIOT)
//
//Copyright(C) 2022 Augusto Baffa, (baffa-6502.baffasoft.com.br)
//
//This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later version.
//
//This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.See the GNU General Public License for more details.
//
//You should have received a copy of the GNU General Public License along with this program; if not, write to the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110 - 1301, USA.
//
////// END LICENSE NOTICE//////
//
//
// Atari 2600 emulator: only the console (6507 + TIA + RIOT + cartridge),
// video and sound through SDL2.
//
//   ./bin/atari2600 game.a26 [options]
//
#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifdef HAVE_SDL2
#define SDL_MAIN_HANDLED
#include <SDL.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include "6502.h"
#include "atari.h"

static Atari2600 vcs;

// ---- 6502 bus ----
uint8_t read6502(uint16_t addr) { return vcs.read(addr); }
uint8_t read6502_debug(uint16_t addr) { return vcs.peek(addr); }
void write6502(uint16_t addr, uint8_t val) { vcs.write(addr, val); }
static void each_instruction(void) { vcs.sync(); }

struct Options {
	std::string cart;
	bool superchip = false;
	bool stereo = false;
	int scale = 3;
	bool window = true;
	long frames = 0;			// stop after N frames (0: run until closed)
	long shot_frame = 0;		// save frame N to shot_file
	std::string shot_file;
	bool trace = false;
};

static void usage(void)
{
	printf("Atari 2600 emulator (6502 + TIA + RIOT)\n\n"
		"usage: atari2600 GAME.a26 [options]\n\n"
		"  --sc              SuperChip RAM (128 bytes at $1000-$10FF)\n"
		"  --stereo          AUD0 left, AUD1 right (default mono)\n"
		"  --scale N         window scale (default 3)\n"
		"  --shot N FILE     save frame N as a BMP\n"
		"  --frames N        quit after N frames\n"
		"  --nowindow        no window and no sound (with --frames/--shot)\n"
		"  --trace           CPU trace on stderr\n\n"
		"cartridges: 2K, 4K, 8K (F8), 16K (F6), 32K (F4)\n\n"
		"keys: arrows + Space (or right Ctrl)  left joystick\n"
		"      W A S D + F                     right joystick\n"
		"      F1 Game Select, F2 Game Reset, F3/F4 color/B&W,\n"
		"      F5/F6 left difficulty A/B, F7/F8 right difficulty A/B,\n"
		"      F9 power off/on, F11 pause, F12 screenshot, Esc quit\n");
}

static bool parse(int argc, char **argv, Options &o)
{
	for (int i = 1; i < argc; i++) {
		std::string a = argv[i];
		bool next = i + 1 < argc;
		if (a == "--sc") o.superchip = true;
		else if (a == "--stereo") o.stereo = true;
		else if (a == "--mono") o.stereo = false;
		else if (a == "--scale" && next) o.scale = atoi(argv[++i]);
		else if (a == "--frames" && next) o.frames = atol(argv[++i]);
		else if (a == "--shot" && i + 2 < argc) { o.shot_frame = atol(argv[++i]); o.shot_file = argv[++i]; }
		else if (a == "--nowindow") o.window = false;
		else if (a == "--trace") o.trace = true;
		else if (a == "-h" || a == "--help") return false;
		else if (a[0] != '-' && o.cart.empty()) o.cart = a;
		else { printf("unknown option: %s\n\n", a.c_str()); return false; }
	}
	if (o.scale < 1) o.scale = 1;
	return !o.cart.empty();
}

#ifdef HAVE_SDL2
struct Host {
	SDL_Window *window = nullptr;
	SDL_Renderer *renderer = nullptr;
	SDL_Texture *texture = nullptr;
	SDL_AudioDeviceID audio = 0;
	int shot_seq = 0;
	bool paused = false;
};

static bool host_open(Host &h, const Options &o, std::string &err)
{
	SDL_SetMainReady();
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
		err = std::string("SDL_Init: ") + SDL_GetError();
		return false;
	}
	int w = 160 * 2 * o.scale, hgt = VIEW_LINES * o.scale;
	std::string title = "Atari 2600 - " + o.cart;
	h.window = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
		w, hgt, SDL_WINDOW_RESIZABLE);
	if (!h.window) { err = std::string("SDL_CreateWindow: ") + SDL_GetError(); return false; }
	h.renderer = SDL_CreateRenderer(h.window, -1, SDL_RENDERER_PRESENTVSYNC);
	if (!h.renderer)
		h.renderer = SDL_CreateRenderer(h.window, -1, 0);
	if (!h.renderer) { err = std::string("SDL_CreateRenderer: ") + SDL_GetError(); return false; }
	SDL_RenderSetLogicalSize(h.renderer, w, hgt);
	h.texture = SDL_CreateTexture(h.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 160, VIEW_LINES);
	if (!h.texture) { err = std::string("SDL_CreateTexture: ") + SDL_GetError(); return false; }

	SDL_AudioSpec want, have;
	SDL_zero(want);
	want.freq = 44100;
	want.format = AUDIO_S16SYS;
	want.channels = 2;
	want.samples = 1024;
	h.audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
	if (h.audio) {
		vcs.tia.set_audio(have.freq, o.stereo);
		SDL_PauseAudioDevice(h.audio, 0);
	}
	else
		fprintf(stderr, "no audio: %s\n", SDL_GetError());
	return true;
}

static void host_close(Host &h)
{
	if (h.audio) SDL_CloseAudioDevice(h.audio);
	if (h.texture) SDL_DestroyTexture(h.texture);
	if (h.renderer) SDL_DestroyRenderer(h.renderer);
	if (h.window) SDL_DestroyWindow(h.window);
	SDL_Quit();
}

static void host_present(Host &h)
{
	void *pixels;
	int pitch;
	if (SDL_LockTexture(h.texture, NULL, &pixels, &pitch) == 0) {
		for (int y = 0; y < VIEW_LINES; y++) {
			uint32_t *dst = (uint32_t *)((uint8_t *)pixels + y * pitch);
			const uint8_t *src = vcs.tia.shown[VIEW_FIRST + y];
			for (int x = 0; x < 160; x++)
				dst[x] = 0xFF000000u | Atari2600::rgb(src[x]);
		}
		SDL_UnlockTexture(h.texture);
	}
	SDL_RenderClear(h.renderer);
	SDL_RenderCopy(h.renderer, h.texture, NULL, NULL);
	SDL_RenderPresent(h.renderer);
}

// returns false to quit
static bool host_events(Host &h)
{
	Controls &c = vcs.ctl;
	SDL_Event e;
	while (SDL_PollEvent(&e)) {
		if (e.type == SDL_QUIT)
			return false;
		if (e.type != SDL_KEYDOWN || e.key.repeat)
			continue;
		switch (e.key.keysym.scancode) {
		case SDL_SCANCODE_ESCAPE: return false;
		case SDL_SCANCODE_F3: c.color = true; break;
		case SDL_SCANCODE_F4: c.color = false; break;
		case SDL_SCANCODE_F5: c.diff_a[0] = true; break;
		case SDL_SCANCODE_F6: c.diff_a[0] = false; break;
		case SDL_SCANCODE_F7: c.diff_a[1] = true; break;
		case SDL_SCANCODE_F8: c.diff_a[1] = false; break;
		case SDL_SCANCODE_F9: vcs.power_on(); break;
		case SDL_SCANCODE_F11: h.paused = !h.paused; break;
		case SDL_SCANCODE_F12: {
			char name[64];
			snprintf(name, sizeof(name), "atari2600_%03d.bmp", h.shot_seq++);
			if (vcs.save_bmp(name))
				fprintf(stderr, "screenshot %s\n", name);
			break;
		}
		default: break;
		}
	}
	const Uint8 *k = SDL_GetKeyboardState(NULL);
	c.up[0]    = k[SDL_SCANCODE_UP];
	c.down[0]  = k[SDL_SCANCODE_DOWN];
	c.left[0]  = k[SDL_SCANCODE_LEFT];
	c.right[0] = k[SDL_SCANCODE_RIGHT];
	c.fire[0]  = k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_RCTRL];
	c.up[1]    = k[SDL_SCANCODE_W];
	c.down[1]  = k[SDL_SCANCODE_S];
	c.left[1]  = k[SDL_SCANCODE_A];
	c.right[1] = k[SDL_SCANCODE_D];
	c.fire[1]  = k[SDL_SCANCODE_F];
	c.select   = k[SDL_SCANCODE_F1];
	c.reset    = k[SDL_SCANCODE_F2];
	vcs.update_inputs();
	return true;
}

static void host_audio(Host &h)
{
	if (h.audio && !vcs.tia.audio.empty()) {
		// keep at most ~100 ms queued
		if (SDL_GetQueuedAudioSize(h.audio) < 44100 * 4 / 10)
			SDL_QueueAudio(h.audio, vcs.tia.audio.data(), (Uint32)(vcs.tia.audio.size() * sizeof(int16_t)));
	}
	vcs.tia.audio.clear();
}
#endif

int main(int argc, char **argv)
{
	Options o;
	if (!parse(argc, argv, o)) {
		usage();
		return 1;
	}
	std::string err;
	if (!vcs.load(o.cart, o.superchip, err)) {
		fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	printf("Atari 2600: %s (%u K, %s%s), CPU %.4f MHz\n", o.cart.c_str(),
		(unsigned)(vcs.cart.size() / 1024), vcs.cart.scheme(),
		vcs.cart.has_superchip() ? ", SuperChip" : "", ATARI_CPU_HZ / 1e6);

	init6502();
	log_6502 = o.trace ? 1 : 0;
	hookexternal(each_instruction);
	vcs.power_on();

#ifdef HAVE_SDL2
	Host h;
	if (o.window && !host_open(h, o, err)) {
		fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
#else
	if (o.window) {
		fprintf(stderr, "built without SDL2: use --nowindow with --frames/--shot\n");
		return 1;
	}
#endif

	// one host frame = 1/60 s of CPU time; pacing by the clock (and vsync)
	const uint32_t slice = ATARI_CPU_HZ / 60;
	long frames = 0;
#ifdef HAVE_SDL2
	uint64_t next = o.window ? SDL_GetPerformanceCounter() : 0;
	const uint64_t period = o.window ? SDL_GetPerformanceFrequency() / 60 : 0;
#endif
	for (;;) {
#ifdef HAVE_SDL2
		if (o.window && !host_events(h))
			break;
		if (!(o.window && h.paused))
#endif
			vcs.run(slice);

		if (o.shot_frame > 0 && (long)vcs.tia.frame_count >= o.shot_frame) {
			if (vcs.save_bmp(o.shot_file))
				fprintf(stderr, "frame %ld saved to %s\n", o.shot_frame, o.shot_file.c_str());
			o.shot_frame = 0;
		}
		if (o.frames > 0 && (long)vcs.tia.frame_count >= o.frames)
			break;

#ifdef HAVE_SDL2
		if (o.window) {
			if (vcs.tia.frame_ready) {
				vcs.tia.frame_ready = false;
				host_present(h);
			}
			host_audio(h);
			next += period;
			uint64_t now = SDL_GetPerformanceCounter();
			if (next > now)
				SDL_Delay((Uint32)((next - now) * 1000 / SDL_GetPerformanceFrequency()));
			else if (now - next > period * 10)
				next = now;		// far behind (window moved, debugger): resync
			continue;
		}
#endif
		vcs.tia.audio.clear();
		if (++frames > 100000 && o.frames == 0 && o.shot_frame == 0)
			break;			// headless without a stop condition
	}

#ifdef HAVE_SDL2
	if (o.window)
		host_close(h);
#endif
	return 0;
}
