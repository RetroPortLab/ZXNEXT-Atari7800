// NEXT7800 control processor: hardware registers (see next/host_soc.v and
// next/a7800next_core.v)
#ifndef HW_H
#define HW_H

#include <stdint.h>

#define REG(n) (*(volatile uint32_t *)(0x10000000u + ((n) << 2)))

#define HOST_CTRL   REG(0x00)   // bit2 OSD
#define HOST_UIO  1
#define HOST_FPGA 2
#define HOST_OSD  4
#define HOST_DATA   REG(0x01)   // write: an OSD byte/word
#define SPI_DATA    REG(0x02)   // write: send byte; read: [8] busy, [7:0] rx
#define SPI_CTRL    REG(0x03)   // [0] SD CS (1 = deselect), [1] card, [2] flash (CS, clock and MISO), [15:8] divider
#define PS2_KBD     REG(0x04)   // read: [8] valid, [7:0] byte (pops)
#define PS2_MOUSE   REG(0x05)
#define KEYB_LO     REG(0x06)   // Next membrane matrix bits 0..31
#define KEYB_HI     REG(0x07)   // bits 32..55
#define PS2_LINES   REG(0x0A)   // write [3:2] data low, [1:0] clk low; read [3:2] data, [1:0] clk
#define UART        REG(0x0B)   // write byte / read [0] busy
#define MISC        REG(0x0C)   // [1] 15 kHz RGB on VGA, [2] DVI (no HDMI audio), [7] reboot to the Next
#define INPUTS      REG(0x0D)   // [5:0] joy L, [13:8] joy R, [18:16] buttons
#define MS_TIMER    REG(0x0E)   // milliseconds since power-on
#define DL_ADDR     REG(0x0F)   // the SRAM: word address
#define DL_DATA     REG(0x10)   // the SRAM: a word there (the address steps)
#define DL_BUSY     REG(0x11)   // [0] a word written or read is still on its way
#define POST        REG(0x12)   // status code
#define SPI_BURST   REG(0x18)   // write: receive N bytes (0xFF out); read: next 32-bit word, first byte in [7:0]
#define JOY_RAW     REG(0x1A)   // [5:0] joy L, [10:6] L: Z Y X A Start, [16:11] joy R, [21:17] R: Z Y X A Start, [22] L Mode, [23] R Mode
#define VIDEO       REG(0x1B)   // [1:0] scanlines, [3] 4:3, [14] 720p
#define CORE_CFG    REG(0x1C)
#define CORE_STAT   REG(0x1D)   // [0] High Score RAM written, [1] left diff A, [2] right diff A, [3] B&W, [4] TIA video, [5] PAL, [13:8] 2600 bank switching
#define CORE_STAT2  REG(0x1E)   // [9:0] the console's lines a frame, [10] clk_sys locked, [11] it is the 2600's
#define SPI_CRC     REG(0x1F)   // read: [0] the last burst (data + its 2 CRC bytes) failed CRC16
#define KEY         REG(0x20)   // [9] pressed, [8] E0, [7:0] PS/2 set 2 code
#define SRAM_RD     REG(0x2B)   // write: read the word at DL_ADDR; read: the word (the address steps)
#define CORE_CFG2   REG(0x2D)   // a job for each pad button, 4 bits each: B C Z Y X A Start Mode
#define CORE_CFG3   REG(0x2E)   // the .a78 header: [15:0] flags, [23:16] mapper, [24] XM, [25] PAL
#define CORE_CFG4   REG(0x2F)   // [22:0] the ROM's size, [26:23] port 1 controller, [30:27] port 2's
#define CORE_CFG5   REG(0x30)   // [8:0] the mouse's paddle, and settings (C5_ below)
#define CORE_CFG6   REG(0x31)   // the mouse's packets (MiSTer's ps2_mouse)
#define KBJOY       REG(0x33)   // the keyboard's controls (0.9): [11:0] player 1, [23:12] player 2, as core_cfg2's joystick bits
#define POS_CFG     REG(0x32)   // the picture's position, 7 bits each (two's complement): HDMI x, y, RGB x, y

#define BTN_DRIVE  (1u << 16)   // "Drive" / DivMMC button
#define BTN_NMI    (1u << 17)   // NMI / Multiface button
#define BTN_RESET  (1u << 18)

// core_cfg (next/a7800next_core.v)
#define CC_RUN        (1u << 0)
#define CC_2600       (1u << 1)
#define CC_REGION(m)  ((uint32_t)(m) << 2)
#define CC_BIOS       (1u << 4)
#define CC_HSC        (1u << 5)
#define CC_DL         (1u << 6)
#define CC_PALETTE(m) ((uint32_t)(m) << 7)
#define CC_BLEND      (1u << 9)
#define CC_TIASTEREO  (1u << 10)
#define CC_MDPAD      (1u << 11)
#define CC_JOYSWAP    (1u << 12)
#define CC_LOWPASS(m) ((uint32_t)(m) << 13)
#define CC_MONO       (1u << 15)
#define CC_JOYOFF     (1u << 16)
#define CC_POKEYMIX   (1u << 17)
#define CC_SWLOAD     (1u << 22)
#define CC_LDIFF_A    (1u << 23)
#define CC_RDIFF_A    (1u << 24)
#define CC_BW         (1u << 25)
#define CC_BIOSSIZE(m) ((uint32_t)(m) << 26)
#define CC_HSCCLR     (1u << 28)
#define CC_SKCLR      (1u << 29)

// core_cfg5
// core_cfg3 [31:26], beside the a78 header
#define C3_IRQ_POKEY1 (1u << 26)
#define C3_IRQ_POKEY2 (1u << 27)
#define C3_IRQ_YM     (1u << 28)
#define C5_OVERSCAN   (1u << 9)
#define C5_CLEARRAND  (1u << 10)
#define C5_SWAPA      (1u << 12)
#define C5_SWAPB      (1u << 13)
#define C5_BANK(b)    ((uint32_t)((b) & 63) << 14)
#define C5_PORTA(m)   ((uint32_t)((m) & 7) << 20)
#define C5_PORTB(m)   ((uint32_t)((m) & 7) << 23)
#define C5_GUN(m)     ((uint32_t)((m) & 3) << 26)
#define C5_PAUSE      (1u << 28)
#define C5_GUNTUNE(m) ((uint32_t)((m) & 7) << 29)

// SRAM (word addresses: next/a7800next_core.v)
#define SRAM_ROM    0x000000u   // the cartridge's ROM, up to 2 MB
#define SRAM_RAM    0x100000u   // its RAM, 256 KB
#define SRAM_BIOS   0x120000u   // the BIOS, up to 32 KB
#define SRAM_HSC    0x124000u   // the High Score Cartridge's RAM, 2 KB
#define SRAM_SK     0x128000u   // the SaveKey's EEPROM, 32 KB

static inline uint32_t millis(void) { return MS_TIMER; }
void delay_ms(uint32_t ms);

#endif
