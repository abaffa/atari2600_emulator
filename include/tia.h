//
// tia.h
//
////// BEGIN LICENSE NOTICE//////
//
//6502 Emulator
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
// CO10444 TIA (Television Interface Adaptor), NTSC.
//
// The TIA is emulated one color clock at a time, "catching up" with the CPU
// whenever a register is accessed and after every instruction. Positions are
// in color clocks: 228 per line, 68 of horizontal blank + 160 pixels.
//
// Implemented: playfield (reflect, score, priority), two players (NUSIZ
// copies and sizes, reflect, vertical delay), two missiles (size, copies,
// RESMP), ball (size, vertical delay), HMOVE (with the 8 pixel blank),
// collisions (gated by VBLANK), WSYNC (RDY), RSYNC, VSYNC/VBLANK, fire
// buttons with latch, both audio channels (polynomial counters, 31.4 kHz).
// Register writes take effect with the TIA's internal delays: PF0-2 two
// color clocks, GRPx/ENAMx/ENABL/REFPx/VBLANK one, HMxx/HMCLR two.
//
#ifndef TIA_H
#define TIA_H

#include <stdint.h>
#include <stddef.h>
#include <vector>

#define TIA_HZ        3579545		// color clock (NTSC crystal)
#define TIA_LINE_CC   228
#define TIA_HBLANK    68
#define TIA_FB_LINES  320			// frame buffer lines (262 used by NTSC games)
#define TIA_AUDIO_HZ  (TIA_HZ / 114.0)	// two audio clocks per line

class Tia {
public:
	Tia();
	void reset();

	// cc = absolute color clock of the bus access
	void write(uint8_t reg, uint8_t val, uint64_t cc);
	uint8_t read(uint8_t reg, uint64_t cc);
	uint8_t peek(uint8_t reg) const;

	void run_to(uint64_t cc);			// render up to this color clock
	uint32_t wsync_stall(uint64_t cc);	// color clocks until the next line starts
	void set_fire(int i, bool pressed);	// T0/T1 inputs (with the VBLANK latch)
	uint64_t clock() const { return cc_now; }

	// ---- video output ----
	uint8_t frame[TIA_FB_LINES][160];	// frame being drawn (color register values)
	uint8_t shown[TIA_FB_LINES][160];	// last complete frame
	int shown_lines;
	bool frame_ready;
	uint64_t frame_count;


	// ---- audio output: samples at 'rate', interleaved L/R ----
	void set_audio(int rate, bool stereo);
	std::vector<int16_t> audio;
	bool keep_raw = false;			// tests: also keep the 31.4 kHz levels
	std::vector<uint8_t> raw_audio;	// channel 0 level | channel 1 level << 4
	size_t raw_mark = 0;			// raw_audio size at the last end of frame

private:
	uint64_t cc_now;
	int hc;			// color clock inside the line (0..227)
	int line;		// line since the end of VSYNC
	bool vsync_on;
	uint8_t vblank;
	bool hmove_blank;

	// registers
	uint8_t nusiz[2], colup[2], colupf, colubk, ctrlpf, refp[2];
	uint8_t pf0, pf1, pf2;
	uint8_t grp[2], grp_old[2], enam[2], enabl, enabl_old;
	uint8_t hm[5];			// P0 P1 M0 M1 BL
	uint8_t vdelp[2], vdelbl, resmp[2];
	int pos[5];				// pixel positions (0..159) P0 P1 M0 M1 BL
	uint16_t collisions;
	bool fire[2];			// T0/T1: INPT4/INPT5, true = pressed
	bool fire_latch[2];

	// delayed register writes
	struct Pending { uint64_t cc; uint8_t reg, val; };
	std::vector<Pending> pending;
	void apply_write(uint8_t reg, uint8_t val);
	void apply_due();

	// precomputed object masks (recomputed when a register changes)
	bool dirty[6];			// P0 P1 M0 M1 BL PF
	uint8_t mask[6][160];
	void rebuild(int obj);

	void step();			// one color clock
	void end_frame();
	void apply_hmove();

	// audio
	struct Channel {
		uint8_t c, f, v;
		uint8_t div;
		uint8_t p4, p5;
		uint16_t p9;
		uint8_t c31, c3, out;
		void reset();
		void clock();
	} ch[2];
	int audio_rate;
	bool audio_stereo;
	double audio_phase;
	void audio_clock();
};

#endif
