//
// cart.cpp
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
// Atari 2600 cartridge (see cart.h).
//
#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "cart.h"

#include <stdio.h>

bool Cartridge::load(const std::string &file, bool sc, std::string &err)
{
	FILE *f = fopen(file.c_str(), "rb");
	if (!f) {
		err = "cannot open " + file;
		return false;
	}
	rom.clear();
	int ch;
	while ((ch = fgetc(f)) != EOF)
		rom.push_back((uint8_t)ch);
	fclose(f);
	rom_size = rom.size();

	hot_first = hot_last = -1;
	switch (rom.size()) {
	case 2048:		// 2K: A11 not used, mirrored in the 4K window
		rom.insert(rom.end(), rom.begin(), rom.end());
		banks = 1;
		break;
	case 4096:
		banks = 1;
		break;
	case 8192:		// F8: $1FF8/$1FF9
		banks = 2; hot_first = 0xFF8; hot_last = 0xFF9;
		break;
	case 16384:		// F6: $1FF6-$1FF9
		banks = 4; hot_first = 0xFF6; hot_last = 0xFF9;
		break;
	case 32768:		// F4: $1FF4-$1FFB
		banks = 8; hot_first = 0xFF4; hot_last = 0xFFB;
		break;
	default:
		err = "unsupported cartridge size (2K, 4K, 8K F8, 16K F6 and 32K F4)";
		return false;
	}
	superchip = sc;
	reset();
	return true;
}

const char *Cartridge::scheme() const
{
	switch (banks) {
	case 2: return "F8";
	case 4: return "F6";
	case 8: return "F4";
	default: return rom_size == 2048 ? "2K" : "4K";
	}
}

void Cartridge::hotspot(uint16_t off)
{
	if (hot_first >= 0 && off >= hot_first && off <= hot_last)
		bank = off - hot_first;
}

uint8_t Cartridge::peek(uint16_t off) const
{
	if (superchip && off >= 0x080 && off < 0x100)
		return sc_ram[off & 0x7F];
	return rom[(size_t)bank * 4096 + off];
}

uint8_t Cartridge::read(uint16_t off)
{
	uint8_t v = peek(off);
	hotspot(off);
	return v;
}

void Cartridge::write(uint16_t off, uint8_t val)
{
	if (superchip && off < 0x080)
		sc_ram[off] = val;
	hotspot(off);
}
