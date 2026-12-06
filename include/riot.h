//
// riot.h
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
// MOS 6532 RIOT (RAM, I/O, Timer): 128 bytes of RAM, two 8 bit ports,
// interval timer (1, 8, 64, 1024 cycles) and PA7 edge detection.
//
//   RS = 0          RAM (A0..A6)
//   RS = 1, A2 = 0  port A data, DDRA, port B data, DDRB (A1..A0)
//   RS = 1, A2 = 1  write: A4 = 1 timer (A1..A0 = interval, A3 = IRQ enable)
//                          A4 = 0 PA7 edge control (A0 = rising, A1 = IRQ enable)
//                   read:  A0 = 0 INTIM (A3 = IRQ enable), A0 = 1 interrupt flags
//
#ifndef RIOT_H
#define RIOT_H

#include <stdint.h>

class Riot6532 {
public:
	Riot6532();
	void reset();

	uint8_t read(bool rs, uint8_t addr);
	uint8_t peek(bool rs, uint8_t addr) const;
	void write(bool rs, uint8_t addr, uint8_t val);
	void tick(uint32_t cycles);
	bool irq() const { return (timer_flag && timer_irq) || (pa7_flag && pa7_irq); }

	// levels on the port pins driven from outside (inputs)
	uint8_t pa_in, pb_in;

	uint8_t ram[128];

private:
	uint8_t ora, orb, ddra, ddrb;
	uint8_t timer;
	uint32_t interval, prescale;
	bool timer_flag, timer_irq;	// while the flag is set the timer counts every cycle
	bool wrapped_now;			// underflow in the last clock (flag not cleared then)
	bool pa7_flag, pa7_irq, pa7_rising, pa7_last;

	uint8_t port_a() const { return (uint8_t)((ora & ddra) | (pa_in & ~ddra)); }
	uint8_t port_b() const { return (uint8_t)((orb & ddrb) | (pb_in & ~ddrb)); }
	void check_pa7();
};

#endif
