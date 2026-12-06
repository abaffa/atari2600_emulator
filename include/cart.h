//
// cart.h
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
// Atari 2600 cartridge: 2K, 4K, 8K (F8), 16K (F6), 32K (F4), optional
// SuperChip RAM (128 bytes: write $1000-$107F, read $1080-$10FF).
// The cartridge sees A0-A11 and is selected by A12 (the 6507 has 13 lines).
//
#ifndef CART_H
#define CART_H

#include <stdint.h>
#include <string>
#include <vector>

class Cartridge {
public:
	bool load(const std::string &file, bool superchip, std::string &err);
	void reset() { bank = banks - 1; }

	uint8_t read(uint16_t off);			// off = A0-A11, with bank switching
	uint8_t peek(uint16_t off) const;	// no side effects
	void write(uint16_t off, uint8_t val);

	size_t size() const { return rom_size; }
	int bank_count() const { return banks; }
	const char *scheme() const;
	bool has_superchip() const { return superchip; }

private:
	std::vector<uint8_t> rom;
	size_t rom_size = 0;
	int banks = 1, bank = 0;
	int hot_first = -1, hot_last = -1;	// bank switching hotspots (offsets)
	bool superchip = false;
	uint8_t sc_ram[128] = { 0 };

	void hotspot(uint16_t off);
};

#endif
