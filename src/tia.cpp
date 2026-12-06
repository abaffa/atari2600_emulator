//
// tia.cpp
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
#include "tia.h"
#include <string.h>

// write registers
enum {
	VSYNC = 0x00, VBLANK, WSYNC, RSYNC, NUSIZ0, NUSIZ1, COLUP0, COLUP1,
	COLUPF, COLUBK, CTRLPF, REFP0, REFP1, PF0, PF1, PF2,
	RESP0 = 0x10, RESP1, RESM0, RESM1, RESBL, AUDC0, AUDC1, AUDF0,
	AUDF1, AUDV0, AUDV1, GRP0, GRP1, ENAM0, ENAM1, ENABL,
	HMP0 = 0x20, HMP1, HMM0, HMM1, HMBL, VDELP0, VDELP1, VDELBL,
	RESMP0, RESMP1, HMOVE, HMCLR, CXCLR
};

// objects
enum { O_P0 = 0, O_P1, O_M0, O_M1, O_BL, O_PF };

// collision latches: bit (2*reg + 1) = D7 of read register reg, bit (2*reg) = D6
#define CX(reg, d7) (1u << ((reg) * 2 + ((d7) ? 1 : 0)))

static uint16_t cx_table[64];

static void build_cx_table(void)
{
	for (int o = 0; o < 64; o++) {
		bool p0 = o & 1, p1 = o & 2, m0 = o & 4, m1 = o & 8, bl = o & 16, pf = o & 32;
		uint16_t c = 0;
		if (m0 && p1) c |= CX(0, 1);	// CXM0P
		if (m0 && p0) c |= CX(0, 0);
		if (m1 && p0) c |= CX(1, 1);	// CXM1P
		if (m1 && p1) c |= CX(1, 0);
		if (p0 && pf) c |= CX(2, 1);	// CXP0FB
		if (p0 && bl) c |= CX(2, 0);
		if (p1 && pf) c |= CX(3, 1);	// CXP1FB
		if (p1 && bl) c |= CX(3, 0);
		if (m0 && pf) c |= CX(4, 1);	// CXM0FB
		if (m0 && bl) c |= CX(4, 0);
		if (m1 && pf) c |= CX(5, 1);	// CXM1FB
		if (m1 && bl) c |= CX(5, 0);
		if (bl && pf) c |= CX(6, 1);	// CXBLPF
		if (p0 && p1) c |= CX(7, 1);	// CXPPMM
		if (m0 && m1) c |= CX(7, 0);
		cx_table[o] = c;
	}
}

// NUSIZ copies (pixel offsets) for players and missiles
static const int copies_n[8] = { 1, 2, 2, 3, 2, 1, 3, 1 };
static const int copies_off[8][3] = {
	{ 0, 0, 0 }, { 0, 16, 0 }, { 0, 32, 0 }, { 0, 16, 32 },
	{ 0, 64, 0 }, { 0, 0, 0 }, { 0, 32, 64 }, { 0, 0, 0 }
};

Tia::Tia()
{
	build_cx_table();
	audio_rate = 0;
	audio_stereo = false;
	frame_count = 0;
	reset();
}

void Tia::Channel::reset()
{
	c = f = v = 0;
	div = 0;
	p4 = 0x0F;
	p5 = 0x1F;
	p9 = 0x1FF;
	c31 = c3 = 0;
	out = 0;
}

void Tia::reset()
{
	cc_now = 0;
	hc = 0;
	line = 0;
	vsync_on = false;
	vblank = 0;
	hmove_blank = false;
	nusiz[0] = nusiz[1] = 0;
	colup[0] = colup[1] = colupf = colubk = 0;
	ctrlpf = refp[0] = refp[1] = 0;
	pf0 = pf1 = pf2 = 0;
	grp[0] = grp[1] = grp_old[0] = grp_old[1] = 0;
	enam[0] = enam[1] = enabl = enabl_old = 0;
	memset(hm, 0, sizeof(hm));
	vdelp[0] = vdelp[1] = vdelbl = 0;
	resmp[0] = resmp[1] = 0;
	for (int i = 0; i < 5; i++)
		pos[i] = 0;
	collisions = 0;
	fire[0] = fire[1] = false;
	fire_latch[0] = fire_latch[1] = false;
	pending.clear();
	for (int i = 0; i < 6; i++)
		dirty[i] = true;
	memset(frame, 0, sizeof(frame));
	memset(shown, 0, sizeof(shown));
	shown_lines = 262;
	frame_ready = false;
	ch[0].reset();
	ch[1].reset();
	audio_phase = 0;
	audio.clear();
}

void Tia::set_audio(int rate, bool stereo)
{
	audio_rate = rate;
	audio_stereo = stereo;
}

// ---------------------------------------------------------------------------
// object masks
// ---------------------------------------------------------------------------

void Tia::rebuild(int obj)
{
	uint8_t *m = mask[obj];
	memset(m, 0, 160);
	dirty[obj] = false;

	switch (obj) {
	case O_P0:
	case O_P1: {
		int i = obj - O_P0;
		uint8_t g = vdelp[i] ? grp_old[i] : grp[i];
		if (!g)
			break;
		int mode = nusiz[i] & 7;
		int scale = (mode == 5) ? 2 : (mode == 7) ? 4 : 1;
		int start = pos[obj] + (scale > 1 ? 1 : 0);	// wide players start one clock later
		for (int c = 0; c < copies_n[mode]; c++) {
			for (int e = 0; e < 8 * scale; e++) {
				int bit = e / scale;
				if (refp[i])
					bit = 7 - bit;
				if ((g >> (7 - bit)) & 1)
					m[(start + copies_off[mode][c] + e) % 160] = 1;
			}
		}
		break;
	}
	case O_M0:
	case O_M1: {
		int i = obj - O_M0;
		if (resmp[i]) {
			// missile locked to the centre of its player and hidden
			int mode = nusiz[i] & 7;
			int centre = (mode == 5) ? 6 : (mode == 7) ? 10 : 3;
			pos[obj] = (pos[O_P0 + i] + centre) % 160;
			break;
		}
		if (!(enam[i] & 2))
			break;
		int mode = nusiz[i] & 7;
		int width = 1 << ((nusiz[i] >> 4) & 3);
		for (int c = 0; c < copies_n[mode]; c++)
			for (int e = 0; e < width; e++)
				m[(pos[obj] + copies_off[mode][c] + e) % 160] = 1;
		break;
	}
	case O_BL: {
		uint8_t en = vdelbl ? enabl_old : enabl;
		if (!(en & 2))
			break;
		int width = 1 << ((ctrlpf >> 4) & 3);
		for (int e = 0; e < width; e++)
			m[(pos[O_BL] + e) % 160] = 1;
		break;
	}
	case O_PF: {
		// 20 bits: PF0 D4..D7, PF1 D7..D0, PF2 D0..D7
		uint8_t bits[20];
		for (int i = 0; i < 4; i++) bits[i] = (pf0 >> (4 + i)) & 1;
		for (int i = 0; i < 8; i++) bits[4 + i] = (pf1 >> (7 - i)) & 1;
		for (int i = 0; i < 8; i++) bits[12 + i] = (pf2 >> i) & 1;
		for (int x = 0; x < 160; x++) {
			int b = (x % 80) / 4;
			if (x >= 80 && (ctrlpf & 1))
				b = 19 - b;		// reflected right half
			m[x] = bits[b];
		}
		break;
	}
	}
}

// ---------------------------------------------------------------------------
// rendering
// ---------------------------------------------------------------------------

void Tia::end_frame()
{
	int n = line < TIA_FB_LINES ? line : TIA_FB_LINES;
	if (n > 0) {
		memcpy(shown, frame, sizeof(frame));
		shown_lines = n;
	}
	frame_ready = true;
	frame_count++;
	raw_mark = raw_audio.size();
}

void Tia::step()
{
	if (hc >= TIA_HBLANK) {
		int x = hc - TIA_HBLANK;
		uint8_t col = 0;

		if (!(hmove_blank && x < 8)) {
			for (int o = 0; o < 6; o++)
				if (dirty[o])
					rebuild(o);

			bool p0 = mask[O_P0][x], p1 = mask[O_P1][x];
			bool m0 = mask[O_M0][x], m1 = mask[O_M1][x];
			bool bl = mask[O_BL][x], pf = mask[O_PF][x];
			if (!(vblank & 0x02))		// VBLANK gates the collision latches
				collisions |= cx_table[p0 | (p1 << 1) | (m0 << 2) | (m1 << 3) | (bl << 4) | (pf << 5)];

			uint8_t pfcol = colupf;
			if ((ctrlpf & 0x06) == 0x02)		// score mode (without PF priority)
				pfcol = (x < 80) ? colup[0] : colup[1];

			col = colubk;
			if (ctrlpf & 0x04) {			// playfield / ball in front
				if (p1 || m1) col = colup[1];
				if (p0 || m0) col = colup[0];
				if (bl) col = colupf;
				if (pf) col = pfcol;
			}
			else {
				if (bl) col = colupf;
				if (pf) col = pfcol;
				if (p1 || m1) col = colup[1];
				if (p0 || m0) col = colup[0];
			}
		}

		if ((vblank & 0x02) || vsync_on)
			col = 0;
		if (line < TIA_FB_LINES)
			frame[line][x] = col;
	}

	if (++hc == TIA_LINE_CC) {
		hc = 0;
		line++;
		hmove_blank = false;
		if (line >= TIA_FB_LINES) {	// no VSYNC from the program
			end_frame();
			line = 0;
		}
	}
	if (hc == 0 || hc == TIA_LINE_CC / 2)
		audio_clock();
}

void Tia::run_to(uint64_t cc)
{
	while (cc_now < cc) {
		apply_due();
		step();
		cc_now++;
	}
	apply_due();
}

uint32_t Tia::wsync_stall(uint64_t cc)
{
	run_to(cc);
	return hc == 0 ? 0 : (uint32_t)(TIA_LINE_CC - hc);
}

void Tia::apply_hmove()
{
	for (int o = 0; o < 5; o++) {
		int motion = ((int8_t)hm[o]) >> 4;	// -8..+7, positive moves left
		pos[o] = ((pos[o] - motion) % 160 + 160) % 160;
		dirty[o] = true;
	}
	if (hc < TIA_HBLANK)
		hmove_blank = true;		// the "HMOVE bar": 8 more clocks of blank
}

// ---------------------------------------------------------------------------
// registers
// ---------------------------------------------------------------------------

// internal delay (color clocks) between the bus write and its effect
static int write_delay(uint8_t reg)
{
	switch (reg) {
	case PF0: case PF1: case PF2:
		return 2;
	case GRP0: case GRP1: case ENAM0: case ENAM1: case ENABL:
	case REFP0: case REFP1: case VBLANK:
		return 1;
	case HMP0: case HMP1: case HMM0: case HMM1: case HMBL: case HMCLR:
		return 2;
	default:
		return 0;
	}
}

void Tia::write(uint8_t reg, uint8_t v, uint64_t cc)
{
	reg &= 0x3F;
	run_to(cc);
	int d = write_delay(reg);
	if (d) {
		Pending p;
		p.cc = cc + d;
		p.reg = reg;
		p.val = v;
		pending.push_back(p);
		return;
	}
	apply_write(reg, v);
}

void Tia::apply_due()
{
	if (pending.empty())
		return;
	for (size_t i = 0; i < pending.size(); ) {
		if (pending[i].cc <= cc_now) {
			Pending p = pending[i];
			pending.erase(pending.begin() + i);
			apply_write(p.reg, p.val);
		}
		else
			i++;
	}
}

void Tia::set_fire(int i, bool pressed)
{
	fire[i] = pressed;
	if (pressed && (vblank & 0x40))
		fire_latch[i] = true;		// latched until VBLANK D6 is cleared
}

void Tia::apply_write(uint8_t reg, uint8_t v)
{
	int x = hc - TIA_HBLANK;

	switch (reg & 0x3F) {
	case VSYNC:
		if ((v & 2) && !vsync_on)
			end_frame();
		if (!(v & 2) && vsync_on)
			line = 0;
		vsync_on = (v & 2) != 0;
		break;
	case VBLANK:
		if (!(v & 0x40))
			fire_latch[0] = fire_latch[1] = false;
		vblank = v;
		break;
	case WSYNC:		// handled by the board (RDY)
		break;
	case RSYNC:		// the line ends 3 color clocks later
		hc = TIA_LINE_CC - 3;
		break;
	case NUSIZ0: nusiz[0] = v; dirty[O_P0] = dirty[O_M0] = true; break;
	case NUSIZ1: nusiz[1] = v; dirty[O_P1] = dirty[O_M1] = true; break;
	case COLUP0: colup[0] = v & 0xFE; break;
	case COLUP1: colup[1] = v & 0xFE; break;
	case COLUPF: colupf = v & 0xFE; break;
	case COLUBK: colubk = v & 0xFE; break;
	case CTRLPF: ctrlpf = v; dirty[O_PF] = dirty[O_BL] = true; break;
	case REFP0: refp[0] = (v & 8) != 0; dirty[O_P0] = true; break;
	case REFP1: refp[1] = (v & 8) != 0; dirty[O_P1] = true; break;
	case PF0: pf0 = v; dirty[O_PF] = true; break;
	case PF1: pf1 = v; dirty[O_PF] = true; break;
	case PF2: pf2 = v; dirty[O_PF] = true; break;
	case RESP0:
	case RESP1: {
		int o = (reg & 0x3F) - RESP0;
		pos[o] = (x < 0) ? 3 : (x + 5) % 160;
		dirty[o] = true;
		dirty[O_M0 + o] = true;		// RESMP follows the player
		break;
	}
	case RESM0:
	case RESM1:
	case RESBL: {
		int o = O_M0 + ((reg & 0x3F) - RESM0);
		pos[o] = (x < 0) ? 2 : (x + 4) % 160;
		dirty[o] = true;
		break;
	}
	case AUDC0: ch[0].c = v & 0x0F; break;
	case AUDC1: ch[1].c = v & 0x0F; break;
	case AUDF0: ch[0].f = v & 0x1F; break;
	case AUDF1: ch[1].f = v & 0x1F; break;
	case AUDV0: ch[0].v = v & 0x0F; break;
	case AUDV1: ch[1].v = v & 0x0F; break;
	case GRP0:
		grp[0] = v;
		grp_old[1] = grp[1];
		dirty[O_P0] = dirty[O_P1] = true;
		break;
	case GRP1:
		grp[1] = v;
		grp_old[0] = grp[0];
		enabl_old = enabl;
		dirty[O_P0] = dirty[O_P1] = dirty[O_BL] = true;
		break;
	case ENAM0: enam[0] = v; dirty[O_M0] = true; break;
	case ENAM1: enam[1] = v; dirty[O_M1] = true; break;
	case ENABL: enabl = v; dirty[O_BL] = true; break;
	case HMP0: hm[O_P0] = v & 0xF0; break;
	case HMP1: hm[O_P1] = v & 0xF0; break;
	case HMM0: hm[O_M0] = v & 0xF0; break;
	case HMM1: hm[O_M1] = v & 0xF0; break;
	case HMBL: hm[O_BL] = v & 0xF0; break;
	case VDELP0: vdelp[0] = v & 1; dirty[O_P0] = true; break;
	case VDELP1: vdelp[1] = v & 1; dirty[O_P1] = true; break;
	case VDELBL: vdelbl = v & 1; dirty[O_BL] = true; break;
	case RESMP0: resmp[0] = v & 2; dirty[O_M0] = true; break;
	case RESMP1: resmp[1] = v & 2; dirty[O_M1] = true; break;
	case HMOVE: apply_hmove(); break;
	case HMCLR: memset(hm, 0, sizeof(hm)); break;
	case CXCLR: collisions = 0; break;
	}
}

uint8_t Tia::peek(uint8_t reg) const
{
	reg &= 0x0F;
	if (reg < 8)
		return (uint8_t)(((collisions >> (reg * 2)) & 3) << 6);
	if (reg < 12)	// INPT0-3: paddles not connected, the capacitors never charge
		return 0x00;
	if (reg < 14) {
		int i = reg - 12;
		bool down = fire[i] || ((vblank & 0x40) && fire_latch[i]);
		return down ? 0x00 : 0x80;
	}
	return 0;
}

uint8_t Tia::read(uint8_t reg, uint64_t cc)
{
	run_to(cc);
	return peek(reg);
}

// ---------------------------------------------------------------------------
// audio: 31.4 kHz, polynomial counters
// ---------------------------------------------------------------------------

static inline void step_p4(uint8_t &p) { uint8_t b = (p ^ (p >> 1)) & 1; p = (uint8_t)((p >> 1) | (b << 3)); }
static inline void step_p5(uint8_t &p) { uint8_t b = (p ^ (p >> 2)) & 1; p = (uint8_t)((p >> 1) | (b << 4)); }
static inline void step_p9(uint16_t &p) { uint16_t b = (p ^ (p >> 4)) & 1; p = (uint16_t)((p >> 1) | (b << 8)); }

void Tia::Channel::clock()
{
	if (div) {			// frequency divider: AUDF + 1
		div--;
		return;
	}
	div = f;

	switch (c) {
	case 0x0: case 0xB:		// set to 1 (volume only, used for sampled sound)
		out = 1;
		break;
	case 0x1:				// 4 bit poly
		step_p4(p4);
		out = p4 & 1;
		break;
	case 0x2:				// div 15 -> 4 bit poly
		c31 = (uint8_t)((c31 + 1) % 31);
		if (c31 == 0 || c31 == 18)
			step_p4(p4);
		out = p4 & 1;
		break;
	case 0x3:				// 5 bit poly -> 4 bit poly
		step_p5(p5);
		if (p5 & 1)
			step_p4(p4);
		out = p4 & 1;
		break;
	case 0x4: case 0x5:		// div 2: pure tone
		out ^= 1;
		break;
	case 0x6: case 0xA:		// div 31: pure tone
		c31 = (uint8_t)((c31 + 1) % 31);
		out = c31 < 18;
		break;
	case 0x7:				// 5 bit poly -> div 2
		step_p5(p5);
		if (p5 & 1)
			out ^= 1;
		break;
	case 0x8:				// 9 bit poly: white noise
		step_p9(p9);
		out = p9 & 1;
		break;
	case 0x9:				// 5 bit poly
		step_p5(p5);
		out = p5 & 1;
		break;
	case 0xC: case 0xD:		// div 6: pure tone, lower
		if (++c3 >= 3) {
			c3 = 0;
			out ^= 1;
		}
		break;
	case 0xE:				// div 93
		if (++c3 >= 3) {
			c3 = 0;
			c31 = (uint8_t)((c31 + 1) % 31);
			out = c31 < 18;
		}
		break;
	case 0xF:				// 5 bit poly div 6
		step_p5(p5);
		if (p5 & 1) {
			if (++c3 >= 3) {
				c3 = 0;
				out ^= 1;
			}
		}
		break;
	}
}

void Tia::audio_clock()
{
	ch[0].clock();
	ch[1].clock();
	if (keep_raw)
		raw_audio.push_back((uint8_t)((ch[0].out ? ch[0].v : 0) | ((ch[1].out ? ch[1].v : 0) << 4)));
	if (!audio_rate)
		return;

	audio_phase += audio_rate;
	while (audio_phase >= TIA_AUDIO_HZ) {
		audio_phase -= TIA_AUDIO_HZ;
		int l = ch[0].out ? ch[0].v : 0;
		int r = ch[1].out ? ch[1].v : 0;
		int16_t sl, sr;
		if (audio_stereo) {
			sl = (int16_t)(l * 2000);
			sr = (int16_t)(r * 2000);
		}
		else {
			sl = sr = (int16_t)((l + r) * 1000);
		}
		audio.push_back(sl);
		audio.push_back(sr);
	}
	// never keep more than one second if nobody is draining the buffer
	if (audio.size() > (size_t)audio_rate * 4)
		audio.erase(audio.begin(), audio.begin() + audio.size() / 2);
}
