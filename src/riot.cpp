//
// riot.cpp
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
#include "riot.h"
#include <string.h>
#include <stdlib.h>

Riot6532::Riot6532()
{
	pa_in = pb_in = 0xFF;
	// RAM content at power up is random on the real chip
	for (int i = 0; i < 128; i++)
		ram[i] = (uint8_t)(rand() & 0xFF);
	reset();
}

void Riot6532::reset()
{
	// /RES clears the ports and the interrupt enables, not the RAM or timer
	ora = orb = ddra = ddrb = 0;
	timer_irq = pa7_irq = false;
	pa7_flag = false;
	pa7_rising = false;
	pa7_last = (port_a() & 0x80) != 0;
	timer = 0xFF;
	interval = 1024;
	prescale = 1024;
	timer_flag = false;
	wrapped_now = false;
}

void Riot6532::check_pa7()
{
	bool now = (port_a() & 0x80) != 0;
	if (now != pa7_last) {
		if (now == pa7_rising)
			pa7_flag = true;
		pa7_last = now;
	}
}

uint8_t Riot6532::peek(bool rs, uint8_t addr) const
{
	if (!rs)
		return ram[addr & 0x7F];

	if (!(addr & 0x04)) {
		switch (addr & 0x03) {
		case 0: return port_a();
		case 1: return ddra;
		case 2: return port_b();
		default: return ddrb;
		}
	}
	if (!(addr & 0x01))
		return timer;
	return (uint8_t)((timer_flag ? 0x80 : 0) | (pa7_flag ? 0x40 : 0));
}

uint8_t Riot6532::read(bool rs, uint8_t addr)
{
	uint8_t v = peek(rs, addr);
	if (rs && (addr & 0x04)) {
		if (!(addr & 0x01)) {		// INTIM
			timer_irq = (addr & 0x08) != 0;
			if (!wrapped_now)		// reading clears the flag: the interval count resumes
				timer_flag = false;
		}
		else {
			pa7_flag = false;		// reading the flags clears the PA7 flag
		}
	}
	return v;
}

void Riot6532::write(bool rs, uint8_t addr, uint8_t val)
{
	if (!rs) {
		ram[addr & 0x7F] = val;
		return;
	}

	if (!(addr & 0x04)) {
		switch (addr & 0x03) {
		case 0: ora = val; break;
		case 1: ddra = val; break;
		case 2: orb = val; break;
		default: ddrb = val; break;
		}
		check_pa7();
		return;
	}

	if (addr & 0x10) {
		static const uint32_t intervals[4] = { 1, 8, 64, 1024 };
		interval = intervals[addr & 0x03];
		timer_irq = (addr & 0x08) != 0;
		timer = val;
		prescale = 1;			// first decrement on the next clock, then every interval
		if (!wrapped_now)
			timer_flag = false;
	}
	else {
		pa7_rising = (addr & 0x01) != 0;
		pa7_irq = (addr & 0x02) != 0;
	}
}

void Riot6532::tick(uint32_t cycles)
{
	while (cycles--) {
		wrapped_now = false;
		if (timer_flag) {
			// after the underflow the timer counts down every clock
			timer--;
			wrapped_now = (timer == 0xFF);
		}
		else if (--prescale == 0) {
			prescale = interval;
			if (timer == 0) {
				timer = 0xFF;
				timer_flag = true;
				wrapped_now = true;
			}
			else {
				timer--;
			}
		}
	}
	check_pa7();
}
