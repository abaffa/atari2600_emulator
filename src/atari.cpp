//
// atari.cpp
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
// Atari 2600 console (see atari.h).
//
#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "atari.h"
#include "6502.h"

#include <stdio.h>
#include <string.h>

// NTSC palette, index = color register value / 2
const uint32_t Atari2600::palette[128] = {
	0x000000, 0x404040, 0x6c6c6c, 0x909090, 0xb0b0b0, 0xc8c8c8, 0xdcdcdc, 0xececec,
	0x444400, 0x646410, 0x848424, 0xa0a034, 0xb8b840, 0xd0d050, 0xe8e85c, 0xfcfc68,
	0x702800, 0x844414, 0x985c28, 0xac783c, 0xbc8c4c, 0xcca05c, 0xdcb468, 0xecc878,
	0x841800, 0x983418, 0xac5030, 0xc06848, 0xd0805c, 0xe09470, 0xeca880, 0xfcbc94,
	0x880000, 0x9c2020, 0xb03c3c, 0xc05858, 0xd07070, 0xe08888, 0xeca0a0, 0xfcb4b4,
	0x78005c, 0x8c2074, 0xa03c88, 0xb0589c, 0xc070b0, 0xd084c0, 0xdc9cd0, 0xecb0e0,
	0x480078, 0x602090, 0x783ca4, 0x8c58b8, 0xa070cc, 0xb484dc, 0xc49cec, 0xd4b0fc,
	0x140084, 0x302098, 0x4c3cac, 0x6858c0, 0x7c70d0, 0x9488e0, 0xa8a0ec, 0xbcb4fc,
	0x000088, 0x1c209c, 0x3840b0, 0x505cc0, 0x6874d0, 0x7c8ce0, 0x90a4ec, 0xa4b8fc,
	0x00187c, 0x1c3890, 0x3854a8, 0x5070bc, 0x6888cc, 0x7c9cdc, 0x90b4ec, 0xa4c8fc,
	0x002c5c, 0x1c4c78, 0x386890, 0x5084ac, 0x689cc0, 0x7cb4d4, 0x90cce8, 0xa4e0fc,
	0x003c2c, 0x1c5c48, 0x387c64, 0x509c80, 0x68b494, 0x7cd0ac, 0x90e4c0, 0xa4fcd4,
	0x003c00, 0x205c20, 0x407c40, 0x5c9c5c, 0x74b474, 0x8cd08c, 0xa4e4a4, 0xb8fcb8,
	0x143800, 0x345c1c, 0x507c38, 0x6c9850, 0x84b468, 0x9ccc7c, 0xb4e490, 0xc8fca4,
	0x2c3000, 0x4c501c, 0x687034, 0x848c4c, 0x9ca864, 0xb4c078, 0xccd488, 0xe0ec9c,
	0x442800, 0x644818, 0x846830, 0xa08444, 0xb89c58, 0xd0b46c, 0xe8cc7c, 0xfce08c
};

bool Atari2600::load(const std::string &file, bool superchip, std::string &err)
{
	return cart.load(file, superchip, err);
}

void Atari2600::power_on()
{
	riot.reset();
	cart.reset();
	update_inputs();
	reset6502();
	riot_cycle = getclockticks();
}

// cycle of the bus access: the read or write of a 6502 instruction is its
// last cycle (getclockticks() is the count before the instruction)
uint64_t Atari2600::access_cycle() const
{
	return getclockticks() + getinstrcycles() - 1;
}

void Atari2600::riot_sync(uint64_t cycle)
{
	if (cycle > riot_cycle) {
		riot.tick((uint32_t)(cycle - riot_cycle));
		riot_cycle = cycle;
	}
}

void Atari2600::sync()
{
	riot_sync(getclockticks());
	tia.run_to(getclockticks() * 3);
}

uint8_t Atari2600::read(uint16_t addr)
{
	uint16_t a = addr & 0x1FFF;		// 13 address lines
	uint8_t v;
	if (a & 0x1000)
		v = cart.read(a & 0x0FFF);
	else if (a & 0x0080) {
		riot_sync(access_cycle());		// timer exact at the cycle of the read
		v = riot.read((a & 0x0200) != 0, (uint8_t)(a & 0x7F));
	}
	else {
		// the TIA drives only D7 and D6: D5-D0 keep the last bus value
		uint8_t t = tia.read(a & 0x0F, access_cycle() * 3);
		v = (uint8_t)((t & 0xC0) | (bus_latch & 0x3F));
	}
	bus_latch = v;
	return v;
}

uint8_t Atari2600::peek(uint16_t addr)
{
	uint16_t a = addr & 0x1FFF;
	if (a & 0x1000)
		return cart.peek(a & 0x0FFF);
	if (a & 0x0080)
		return riot.peek((a & 0x0200) != 0, (uint8_t)(a & 0x7F));
	return (uint8_t)((tia.peek(a & 0x0F) & 0xC0) | (bus_latch & 0x3F));
}

void Atari2600::write(uint16_t addr, uint8_t val)
{
	uint16_t a = addr & 0x1FFF;
	bus_latch = val;
	if (a & 0x1000) {
		cart.write(a & 0x0FFF, val);
	}
	else if (a & 0x0080) {
		riot_sync(access_cycle());
		riot.write((a & 0x0200) != 0, (uint8_t)(a & 0x7F), val);
	}
	else {
		uint8_t reg = a & 0x3F;
		uint64_t cc = access_cycle() * 3;
		tia.write(reg, val, cc);
		if (reg == 0x02) {
			// WSYNC: RDY low from the write until the next line starts; the
			// CPU stops for what is left after the write cycle
			int64_t left = (int64_t)tia.wsync_stall(cc) - 3;
			if (left > 0)
				waitstates((uint32_t)((left + 2) / 3));
		}
	}
}

void Atari2600::run(uint32_t cycles)
{
	uint64_t end = getclockticks() + cycles;
	while (getclockticks() < end)
		step6502();
	sync();
}

// joysticks and console switches -> RIOT ports and TIA fire inputs
void Atari2600::update_inputs()
{
	uint8_t pa = 0xFF;
	if (ctl.right[0]) pa &= ~0x80;
	if (ctl.left[0])  pa &= ~0x40;
	if (ctl.down[0])  pa &= ~0x20;
	if (ctl.up[0])    pa &= ~0x10;
	if (ctl.right[1]) pa &= ~0x08;
	if (ctl.left[1])  pa &= ~0x04;
	if (ctl.down[1])  pa &= ~0x02;
	if (ctl.up[1])    pa &= ~0x01;
	riot.pa_in = pa;

	uint8_t pb = 0x00;
	if (!ctl.reset)    pb |= 0x01;		// Game Reset, active low
	if (!ctl.select)   pb |= 0x02;		// Game Select, active low
	if (ctl.color)     pb |= 0x08;		// TV type: 1 = color
	if (ctl.diff_a[0]) pb |= 0x40;		// left difficulty: 1 = A
	if (ctl.diff_a[1]) pb |= 0x80;		// right difficulty
	riot.pb_in = pb;

	tia.set_fire(0, ctl.fire[0]);
	tia.set_fire(1, ctl.fire[1]);
}

bool Atari2600::save_bmp(const std::string &file) const
{
	const int w = 320, h = VIEW_LINES;	// pixels doubled horizontally
	FILE *f = fopen(file.c_str(), "wb");
	if (!f)
		return false;
	uint32_t row = w * 3, size = 54 + row * h;
	uint8_t hdr[54];
	memset(hdr, 0, sizeof(hdr));
	hdr[0] = 'B'; hdr[1] = 'M';
	hdr[2] = size & 0xFF; hdr[3] = (size >> 8) & 0xFF; hdr[4] = (size >> 16) & 0xFF;
	hdr[10] = 54; hdr[14] = 40;
	hdr[18] = w & 0xFF; hdr[19] = w >> 8;
	hdr[22] = h & 0xFF; hdr[23] = h >> 8;
	hdr[26] = 1; hdr[28] = 24;
	fwrite(hdr, 1, 54, f);
	for (int y = h - 1; y >= 0; y--) {
		for (int x = 0; x < w; x++) {
			uint32_t c = rgb(tia.shown[VIEW_FIRST + y][x / 2]);
			uint8_t px[3] = { (uint8_t)(c & 0xFF), (uint8_t)((c >> 8) & 0xFF), (uint8_t)(c >> 16) };
			fwrite(px, 1, 3, f);
		}
	}
	fclose(f);
	return true;
}
