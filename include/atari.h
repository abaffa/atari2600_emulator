//
// atari.h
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
// Atari 2600 console: 6507 (6502 core, 13 address lines), TIA, RIOT 6532
// and cartridge, with the standard memory map:
//
//   A12 = 1                 cartridge ($1000-$1FFF, seen at $F000-$FFFF)
//   A12 = 0, A7 = 0         TIA  (write $00-$3F, read $00-$0F, mirrored)
//   A12 = 0, A7 = 1, A9 = 0 RIOT RAM, 128 bytes ($80-$FF, stack at $180)
//   A12 = 0, A7 = 1, A9 = 1 RIOT I/O and timer ($280-$29F)
//
// The CPU runs at 1.1932 MHz (TIA PHI0 = 3.579545 MHz / 3): one CPU cycle is
// three color clocks. WSYNC holds the CPU (RDY) until the next line.
//
#ifndef ATARI_H
#define ATARI_H

#include <stdint.h>
#include <string>

#include "tia.h"
#include "riot.h"
#include "cart.h"

#define ATARI_CPU_HZ 1193182		// 3.579545 MHz / 3
#define CYCLES_PER_FRAME 19912		// 262 lines x 76 cycles (NTSC)

// visible part of the NTSC frame (lines counted from the end of VSYNC)
#define VIEW_FIRST 30
#define VIEW_LINES 210

struct Controls {
	bool up[2] = { false, false }, down[2] = { false, false };
	bool left[2] = { false, false }, right[2] = { false, false };
	bool fire[2] = { false, false };
	bool reset = false, select = false;	// console Game Reset (Start) and Game Select
	bool color = true;					// TV type: color / B&W
	bool diff_a[2] = { false, false };	// difficulty switches: A (true) or B
};

class Atari2600 {
public:
	Tia tia;
	Riot6532 riot;
	Cartridge cart;
	Controls ctl;

	bool load(const std::string &file, bool superchip, std::string &err);
	void power_on();			// RESET of the 6507 and the RIOT
	void run(uint32_t cycles);	// runs the CPU for about this many cycles
	void update_inputs();		// Controls -> RIOT ports and TIA fire inputs

	// bus (called by read6502 / write6502)
	uint8_t read(uint16_t addr);
	uint8_t peek(uint16_t addr);
	void write(uint16_t addr, uint8_t val);
	void sync();				// TIA and RIOT up to the current CPU cycle

	bool save_bmp(const std::string &file) const;
	static uint32_t rgb(uint8_t color) { return palette[color >> 1]; }

private:
	static const uint32_t palette[128];
	uint8_t bus_latch = 0xFF;	// last value on the data bus
	uint64_t riot_cycle = 0;

	uint64_t access_cycle() const;
	void riot_sync(uint64_t cycle);
};

#endif
