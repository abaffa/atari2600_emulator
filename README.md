# Baffatari 2600 Emulator

A small Atari 2600 (VCS) emulator: just the console, a 6502 core running as the 6507, the TIA, the RIOT 6532 and the cartridge, with video, sound and keyboard through SDL2. There is no Apple-1, Woz Monitor or bus of boards: the cartridge starts at power on, like on the real console.

It uses the same CPU, TIA and RIOT code as the Baffatari 2600 in the Baffa-6502 Apple-1 emulator, and gives the same frames, sound and RIOT ports as its `--a26-cart` mode.

## Build

```
make            # with SDL2 (sdl2-config must be in the PATH)
make SDL=0      # headless: only --nowindow with --frames/--shot
```

## Run

```
./bin/atari2600 roms/baffademo.a26
./bin/atari2600 game.a26 --stereo --scale 4
./bin/atari2600 game.a26 --nowindow --shot 120 frame.bmp --frames 121
```

| option | |
|---|---|
| `--sc` | SuperChip RAM, 128 bytes (write $1000-$107F, read $1080-$10FF) |
| `--stereo` | AUD0 on the left, AUD1 on the right (default mono) |
| `--scale N` | window scale (default 3) |
| `--shot N FILE` | save frame N as a BMP |
| `--frames N` | quit after N frames |
| `--nowindow` | no window and no sound (for tests) |
| `--trace` | CPU trace on stderr |

Cartridges: 2K, 4K, 8K (F8), 16K (F6) and 32K (F4).

## Keys

| key | |
|---|---|
| arrows + Space (or right Ctrl) | left joystick |
| W A S D + F | right joystick |
| F1 / F2 | Game Select / Game Reset |
| F3 / F4 | TV type color / B&W |
| F5 / F6 | left difficulty A / B |
| F7 / F8 | right difficulty A / B |
| F9 | power off and on |
| F11 | pause |
| F12 | screenshot (BMP) |
| Esc | quit |

## Memory map (6507, 13 address lines)

| address | |
|---|---|
| A12 = 1 ($1000-$1FFF, seen at $F000-$FFFF) | cartridge |
| A12 = 0, A7 = 0 ($00-$7F) | TIA: write $00-$3F, read $00-$0F (D7/D6; D5-D0 keep the last bus value) |
| A12 = 0, A7 = 1, A9 = 0 ($80-$FF) | RIOT RAM, 128 bytes (stack at $180) |
| A12 = 0, A7 = 1, A9 = 1 ($280-$29F) | RIOT: SWCHA, SWACNT, SWCHB, SWBCNT, INTIM, TIMINT, TIM1T ... T1024T |

Every block repeats wherever the lines that are not decoded change.

## Timing

The CPU runs at 1.1932 MHz (3.579545 MHz / 3): every CPU cycle is three TIA color clocks, a line is 76 cycles and an NTSC frame 262 lines (19912 cycles). The TIA is run up to the cycle of each access, so writes land on the right pixel; WSYNC holds the CPU until the next line (RDY), and the RIOT timer is exact at the cycle of each read. The sound (two channels, polynomial counters at 31.4 kHz) is resampled to 44.1 kHz.

## Files

| | |
|---|---|
| `src/6502.cpp` | 6502 core (NMOS, BCD, undocumented opcodes) |
| `src/tia.cpp` | TIA: video, collisions, input latches, audio |
| `src/riot.cpp` | RIOT 6532: RAM, ports, timer |
| `src/cart.cpp` | cartridge and bank switching |
| `src/atari.cpp` | the console: memory map, timing, inputs, palette |
| `src/main.cpp` | SDL2 front end and options |
| `roms/baffademo.asm` | demo cartridge (two players and a ball), `tools/asm6502.py` assembles it |
| `tests/vcs_test.cpp` | checks: bank switching, SuperChip, mirrors, frame timing, inputs, RIOT timer |

```
g++ -O2 -I include tests/vcs_test.cpp src/6502.cpp src/tia.cpp src/riot.cpp src/cart.cpp src/atari.cpp -o bin/vcs_test
./bin/vcs_test roms/baffademo.a26
```

## License

GNU General Public License v2 or later. Copyright (C) 2022 Augusto Baffa (baffa-6502.baffasoft.com.br).
