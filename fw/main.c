// NEXT7800 control firmware: loads Atari 7800 and 2600 cartridges from the
// SD card into the SRAM (reading the .a78 header, as MiSTer's Atari7800.sv
// does), loads the BIOS and the High Score Cartridge's saves, and runs the
// OSD menu.  (NEXTOric's firmware, made over for the Atari: its menu,
// settings file and file list are the same, with NEXTSNES's Controls,
// Picture and Sound pages.)
//
// GPL-3.0
#include "lib.h"
#include "hw.h"
#include "osd.h"
#include "icons.h"
#include "input.h"
#include "fatfs/ff.h"

#define VERSION "NEXT7800 0.21"

// Drives: 0: and 1: are the first FAT32 or exFAT partition of SD0 (the card the
// Next boots from) and SD1; 2: and 3: are SD0's partitions 2 and 3.
PARTITION VolToPart[FF_VOLUMES] = { {0,0}, {1,0}, {0,2}, {0,3} };
static FATFS fs[FF_VOLUMES];
static int sd_mounted;
static int card_ok[FF_VOLUMES];
static int home_card;            // the card with /a7800: the default drive

// ------------------------------------------------------------ settings
static char game[PATH_LEN];      // the cartridge (its path)
static uint8_t region;           // 0 automatic, 1 NTSC, 2 PAL
static uint8_t use_bios;         // boot 7800 games through the BIOS (if /a7800/boot0.rom is there)
static uint8_t hsc_mode;         // High Score Cartridge: 0 automatic, 1 on, 2 off
static uint8_t blend = 1;        // 2600 flicker blend
static uint8_t palette;          // 0 warm, 1 cool, 2 hot
static uint8_t mdpad = 1;        // Mega Drive pads
static uint8_t joyswap;          // player 1 on the right-hand port
static uint8_t port_ctl[2];      // per port: 0 as the cartridge says, 1 joystick, 2 paddles, 3 light gun, 4 trakball, 5 SaveKey
static uint8_t pd_swap[2];       // per port: paddles A and B swapped
static uint8_t gun_tune = 2;     // (0.17) the light gun's aim, 0-7 (shown as -2..+5: 2, MiSTer's 0 + 2 steps, hit right on its crosshair)
static uint8_t gun_size;         // the light gun's crosshair: 0 small, 1 medium, 2 big, 3 none
static uint8_t bank;             // 2600 bank switching: 0 detected, else detect2600.sv's number
static uint8_t overscan;         // show the overscan
static uint8_t clear_rand;       // the RAM starts random (else zero)
static uint8_t pause_menu;       // the game stands still while the menu is open
// the picture's position, -50..+50 each, kept as 0..100 (50: the middle)
static uint8_t pos[4] = { 50, 50, 50, 50 };   // HDMI left-right, up-down, RGB left-right, up-down
// (0.9) the keyboard's controls (input.h's KM_ order): player 1 up, down,
// left, right, fire 1, fire 2; player 2's; select, reset, pause, left and
// right difficulty
static const uint16_t keys_default[KM_COUNT] = { 0x175, 0x172, 0x16B, 0x174, 0x029, 0x011,
	0x01D, 0x01B, 0x01C, 0x023, 0x014, 0x012,  0x005, 0x006, 0x004, 0x00C, 0x003 };
static uint16_t keys[KM_COUNT];
static uint8_t pokey2_mode;      // the second POKEY ($440): 0 as the game says, 1 always fitted
static uint8_t pokey_irq_mode;   // POKEY / YM2151 interrupts: 0 as the game says, 1 on, 2 off
static uint8_t pokey_mix;        // two POKEYs: 0 left and right, 1 both in the middle
static uint32_t hdr_c3;          // core_cfg3 as the game's header has it
static uint8_t hdr_irq;          // the v4 header's interrupts: [0] POKEY 1, [1] POKEY 2, [2] YM2151
static uint32_t mouse_val = 128; // the mouse's paddle position and button (core_cfg5 [8:0])
// the pad buttons' jobs, in the order B C Z Y X A Start Mode
enum { J_NONE, J_FIRE1, J_FIRE2, J_PAUSE, J_SELECT, J_RESET, J_LDIFF, J_RDIFF, JOBS };
// (0.20, 0.21: Tyke's layout) B fire 2, Z reset, Y left difficulty, A fire 1, Start pause, Mode select
static const uint8_t job_default[8] = { J_FIRE2, J_NONE, J_RESET, J_LDIFF, J_NONE, J_FIRE1, J_PAUSE, J_SELECT };
static uint8_t job[8] = { J_FIRE2, J_NONE, J_RESET, J_LDIFF, J_NONE, J_FIRE1, J_PAUSE, J_SELECT };
static uint8_t ldiff_a, rdiff_a, bw;   // the console's switches (difficulty A = "pro"; 2600 black & white)
static uint8_t hdmi720 = 1;      // a new install starts at 720p
static uint8_t aspect43 = 1;     // 720p: 4:3 (896 wide) or 1024
static uint8_t sharp;            // 720p: whole pixels
static uint8_t scanlines;
static uint8_t cblend;           // composite blend (each pixel with the one before)
static uint8_t pal576;           // PAL games as 720x576p 50 Hz (480p only)
static uint8_t vga_mode;         // VGA connector: 0 as the Next is set up, 1 31 kHz, 2 15 kHz RGB
static int8_t  next_rgb = -1;    // the Next's config.ini: 1 scandoubler=0 (RGB), 0 VGA, -1 not found
static uint8_t tia_stereo;       // the TIA's two voices left and right
static uint8_t mono;
static uint8_t lowpass;          // 0 off, 1 light, 2 strong
static uint8_t hdmi_audio = 1;
static uint8_t autoload = 1;     // start the last game

static int running;              // a game is in
static int is2600;               // ... and it is a 2600 one
static int has_bios;             // /a7800/boot0.rom loaded
static uint32_t bios_bytes;
static int hsc_on;               // the High Score Cartridge is in for this game
static char status_msg[34];
static char cart_info[34];       // the game's type, for the menu

static const char *cfg_name(void) { return "/a7800/next7800.cfg"; }
static int atoi_(const char *v) { int n = 0; while (*v >= '0' && *v <= '9') n = n * 10 + *v++ - '0'; return n; }

static const struct { const char *key; uint8_t *v; uint8_t max; } cfg_num[] = {
	{ "region", &region, 2 }, { "bios", &use_bios, 1 }, { "high_score", &hsc_mode, 2 }, { "flicker_blend", &blend, 1 },
	{ "palette", &palette, 2 }, { "megadrive_pads", &mdpad, 1 }, { "swap_ports", &joyswap, 1 },
	{ "port1", &port_ctl[0], 5 }, { "port2", &port_ctl[1], 5 }, { "paddles1_swap", &pd_swap[0], 1 }, { "paddles2_swap", &pd_swap[1], 1 },
	{ "gun_crosshair", &gun_size, 3 }, { "gun_aim", &gun_tune, 7 }, { "overscan", &overscan, 1 }, { "clear_random", &clear_rand, 1 }, { "pause_with_menu", &pause_menu, 1 },
	{ "hdmi_left_right", &pos[0], 100 }, { "hdmi_up_down", &pos[1], 100 }, { "rgb_left_right", &pos[2], 100 }, { "rgb_up_down", &pos[3], 100 },
	{ "second_pokey", &pokey2_mode, 1 }, { "pokey_interrupts", &pokey_irq_mode, 2 }, { "pokeys_middle", &pokey_mix, 1 },
	{ "job_b", &job[0], JOBS - 1 }, { "job_c", &job[1], JOBS - 1 }, { "job_z", &job[2], JOBS - 1 }, { "job_y", &job[3], JOBS - 1 },
	{ "job_x", &job[4], JOBS - 1 }, { "job_a", &job[5], JOBS - 1 }, { "job_start", &job[6], JOBS - 1 }, { "job_mode", &job[7], JOBS - 1 },
	{ "left_difficulty_a", &ldiff_a, 1 }, { "right_difficulty_a", &rdiff_a, 1 }, { "black_white", &bw, 1 },
	{ "aspect43", &aspect43, 1 }, { "sharp", &sharp, 1 }, { "scanlines", &scanlines, 3 }, { "composite_blend", &cblend, 1 },
	{ "pal576", &pal576, 1 }, { "tia_stereo", &tia_stereo, 1 }, { "mono", &mono, 1 }, { "lowpass", &lowpass, 2 },
	{ "hdmi_audio", &hdmi_audio, 1 }, { "autoload", &autoload, 1 },
};
#define CFG_NUMS (sizeof(cfg_num) / sizeof(cfg_num[0]))

static void cfg_save(void)
{
	FIL fl; UINT n; char *line = (char *)scratch;
	if (f_open(&fl, cfg_name(), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
	snprintf_(line, sizeof(scratch), "game=%s\nhdmi_video=%s\nvga=%s\n", game, hdmi720 ? "720p" : "480p",
	          vga_mode == 1 ? "31k" : vga_mode == 2 ? "15k" : "auto");
	for (unsigned i = 0; i < CFG_NUMS; i++) { int l = strlen(line); snprintf_(line + l, sizeof(scratch) - l, "%s=%u\n", cfg_num[i].key, *cfg_num[i].v); }
	{ int l = strlen(line); snprintf_(line + l, sizeof(scratch) - l, "keys="); }
	for (int i = 0; i < KM_COUNT; i++) { int l = strlen(line); snprintf_(line + l, sizeof(scratch) - l, i ? ",%u" : "%u", keys[i]); }
	{ int l = strlen(line); snprintf_(line + l, sizeof(scratch) - l, "\n"); }
	f_write(&fl, line, strlen(line), &n);
	f_close(&fl);
}

// The Next's own video setting (NextZXOS keeps it): scandoubler=0 is 15 kHz
// RGB for SCART, 1 is 31 kHz VGA (NEXTMegaCD's)
static __attribute__((noinline)) void next_cfg_load(void)
{
	FIL f; UINT n;
	if (f_open(&f, "0:/machines/next/config.ini", FA_READ) != FR_OK &&
	    f_open(&f, "1:/machines/next/config.ini", FA_READ) != FR_OK) return;
	char *data = (char *)scratch;
	f_read(&f, data, sizeof(scratch) - 1, &n);
	data[n] = 0;
	f_close(&f);
	for (char *l = data; *l; ) {
		char *e = strchr(l, '\n'); if (e) *e = 0;
		char *c = strchr(l, ';'); if (c) *c = 0;
		while (*l == ' ' || *l == '\t') l++;
		if (!memcmp(l, "scandoubler", 11)) {
			char *v = strchr(l, '=');
			if (v) { v++; while (*v == ' ') v++; next_rgb = *v == '0'; }
		}
		if (!e) break;
		l = e + 1;
	}
}

static __attribute__((noinline)) void cfg_load(void)
{
	FIL fl; UINT n;
	if (f_open(&fl, cfg_name(), FA_READ) != FR_OK) return;
	char *data = (char *)scratch;
	f_read(&fl, data, sizeof(scratch) - 1, &n);
	data[n] = 0;
	f_close(&fl);
	for (char *l = data; *l; ) {
		char *e = strchr(l, '\n'); if (e) *e = 0;
		char *r = strchr(l, '\r'); if (r) *r = 0;
		char *v = strchr(l, '=');
		if (v) {
			*v++ = 0;
			if (!strcmp(l, "game")) strlcpy_(game, v, PATH_LEN);
			else if (!strcmp(l, "hdmi_video")) hdmi720 = !strcmp(v, "720p");
			else if (!strcmp(l, "keys")) {
				for (int i = 0; i < KM_COUNT && *v; i++) {
					int x = atoi_(v); keys[i] = x < 0x200 ? x : 0;
					while (*v && *v != ',') v++;
					if (*v == ',') v++;
				}
			}
			else if (!strcmp(l, "vga")) vga_mode = !strcmp(v, "31k") ? 1 : !strcmp(v, "15k") ? 2 : 0;
			else for (unsigned i = 0; i < CFG_NUMS; i++) if (!strcmp(l, cfg_num[i].key)) { int x = atoi_(v); *cfg_num[i].v = x > cfg_num[i].max ? cfg_num[i].max : x; }
		}
		if (!e) break;
		l = e + 1;
	}
}

// ------------------------------------------------------------ core control
static uint32_t cfg_shadow;      // the bits only the loader sets: run, 2600, BIOS, HSC, the download

// 15 kHz RGB on the VGA connector (HDMI then 480p, without the menu)
static int vga_rgb(void) { return vga_mode == 2 || (vga_mode == 0 && next_rgb == 1); }

static void set_video(void)
{
	VIDEO = (scanlines & 3) | (aspect43 ? 8u : 0) | (sharp ? 0x10u : 0) | (cblend ? 0x40u : 0) |
	        (pal576 ? 0x100u : 0) | ((uint32_t)hdmi720 << 14);
	MISC  = (hdmi_audio ? 0 : MISC_DVI) | (vga_rgb() ? MISC_RGB15K : 0);
	uint32_t p = 0;
	for (int i = 0; i < 4; i++) p |= (uint32_t)((pos[i] - 50) & 0x7F) << (i * 7);
	POS_CFG = p;
}

static int joyoff_set;           // the pads kept from the game, as core_write last wrote it
static void core_write(void)
{
	uint32_t c = cfg_shadow & (CC_RUN | CC_2600 | CC_BIOS | CC_HSC | CC_DL | CC_BIOSSIZE(3) | CC_SWLOAD | CC_HSCCLR | CC_SKCLR);
	c |= CC_REGION(region) | CC_PALETTE(palette) | CC_LOWPASS(lowpass);
	if (blend)       c |= CC_BLEND;
	if (tia_stereo)  c |= CC_TIASTEREO;
	if (mdpad)       c |= CC_MDPAD;
	if (joyswap)     c |= CC_JOYSWAP;
	if (mono)        c |= CC_MONO;
	if (pokey_mix)   c |= CC_POKEYMIX;
	joyoff_set = osd_visible() || input_pads_held();
	if (joyoff_set) c |= CC_JOYOFF;
	if (ldiff_a)     c |= CC_LDIFF_A;
	if (rdiff_a)     c |= CC_RDIFF_A;
	if (bw)          c |= CC_BW;
	CORE_CFG = c;
	uint32_t m = 0;
	for (int b = 0; b < 8; b++) m |= (uint32_t)(job[b] & 15) << (b * 4);
	CORE_CFG2 = m;
	CORE_CFG5 = (mouse_val & 0x1FF) | (overscan ? C5_OVERSCAN : 0) | (clear_rand ? C5_CLEARRAND : 0) |
	            (pd_swap[0] ? C5_SWAPA : 0) | (pd_swap[1] ? C5_SWAPB : 0) | C5_BANK(bank) |
	            C5_PORTA(port_ctl[0]) | C5_PORTB(port_ctl[1]) | C5_GUN(gun_size) | C5_GUNTUNE(gun_tune) |
	            (pause_menu && osd_visible() && running ? C5_PAUSE : 0);
	// the header's sound chips, with the menu's POKEY choices
	uint32_t c3 = hdr_c3;
	if (!is2600) {
		if (pokey2_mode) c3 |= 0x400;                // (a POKEY at $440)
		uint32_t irq = pokey_irq_mode == 0 ? hdr_irq : pokey_irq_mode == 1 ? 7 : 0;
		if (irq & 1) c3 |= C3_IRQ_POKEY1;
		if (irq & 2) c3 |= C3_IRQ_POKEY2;
		if (irq & 4) c3 |= C3_IRQ_YM;
	}
	CORE_CFG3 = c3;
}

// the switches as the menu has them, into the core (it flips them itself
// when a button with that job is pressed; the menu reads them back)
static void switches_load(void)
{
	cfg_shadow |= CC_SWLOAD; core_write();
	cfg_shadow &= ~CC_SWLOAD; core_write();
}
static void switches_read(void)
{
	uint32_t s = CORE_STAT;
	ldiff_a = (s >> 1) & 1; rdiff_a = (s >> 2) & 1; bw = (s >> 3) & 1;
}

// ------------------------------------------------------------ the SRAM
static void sram_wait(void) { while (DL_BUSY & 1) ; }

// bytes from a file into the SRAM at a word address (an even byte in a
// word's low half); 0 if it could not be read whole
static int file_to_sram(FIL *f, uint32_t waddr, uint32_t size)
{
	UINT n;
	uint32_t a = 0;
	DL_ADDR = waddr;
	while (a < size) {
		uint32_t want = size - a > 2048 ? 2048 : size - a;
		if (f_read(f, scratch, want, &n) != FR_OK || !n) break;
		if (n & 1) scratch[n] = 0;
		for (UINT i = 0; i < n; i += 2) DL_DATA = scratch[i] | ((uint32_t)scratch[i + 1] << 8);
		a += n;
	}
	sram_wait();
	return a >= size;
}

static void fill_sram(uint32_t waddr, uint32_t words, uint16_t v)
{
	DL_ADDR = waddr;
	while (words--) DL_DATA = v;
	sram_wait();
}

static uint16_t sram_word(void)
{
	SRAM_RD = 0;
	sram_wait();
	return (uint16_t)SRAM_RD;
}

// ------------------------------------------------------------ BIOS and High Score Cartridge
// The BIOS: /a7800/boot0.rom (MiSTer's name), 4 KB (PAL) or 16 KB (NTSC)
static void bios_load(void)
{
	FIL fl;
	has_bios = 0;
	if (f_open(&fl, "/a7800/boot0.rom", FA_READ) != FR_OK) return;
	uint32_t size = f_size(&fl);
	if (size == 4096 || size == 16384 || size == 32768) {
		has_bios = file_to_sram(&fl, SRAM_BIOS, size);
		bios_bytes = size;
	}
	f_close(&fl);
}

// The High Score Cartridge's 2 KB, kept as a real one keeps it: one for
// all games, /a7800/hsc.sav.  Read when a game that has it starts, written
// when the game has changed it (and the menu opens, or a few seconds after).
static void hsc_load(void)
{
	FIL fl;
	fill_sram(SRAM_HSC, 1024, 0);
	if (f_open(&fl, "/a7800/hsc.sav", FA_READ) != FR_OK) return;
	if (f_size(&fl) >= 2048) file_to_sram(&fl, SRAM_HSC, 2048);
	f_close(&fl);
}

static void hsc_save(void)
{
	FIL fl; UINT n;
	cfg_shadow |= CC_HSCCLR; core_write();
	cfg_shadow &= ~CC_HSCCLR; core_write();
	if (f_open(&fl, "/a7800/hsc.sav", FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
	DL_ADDR = SRAM_HSC;
	for (int i = 0; i < 2048; i += 2) { uint16_t w = sram_word(); scratch[i] = w; scratch[i + 1] = w >> 8; }
	f_write(&fl, scratch, 2048, &n);
	f_close(&fl);
}

static void hsc_poll(int now)
{
	static uint32_t t0;
	if (!running || !hsc_on || !(CORE_STAT & 1)) { t0 = 0; return; }
	if (!t0) t0 = millis() | 1;
	if (now || millis() - t0 > 3000) { hsc_save(); t0 = 0; }
}

// The SaveKey's 32 KB (a controller port's EEPROM, which some 2600 and 7800
// homebrew games save to): /a7800/savekey.sav, read at start-up, written
// when a game has changed it (and the menu opens, or a few seconds after)
static void sk_load(void)
{
	FIL fl;
	fill_sram(SRAM_SK, 16384, 0xFFFF);              // (a new EEPROM reads FF)
	if (f_open(&fl, "/a7800/savekey.sav", FA_READ) != FR_OK) return;
	if (f_size(&fl) >= 32768) file_to_sram(&fl, SRAM_SK, 32768);
	f_close(&fl);
}

static void sk_save(void)
{
	FIL fl; UINT n;
	cfg_shadow |= CC_SKCLR; core_write();
	cfg_shadow &= ~CC_SKCLR; core_write();
	if (f_open(&fl, "/a7800/savekey.sav", FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return;
	DL_ADDR = SRAM_SK;
	for (uint32_t a = 0; a < 32768; a += 2048) {
		for (int i = 0; i < 2048; i += 2) { uint16_t w = sram_word(); scratch[i] = w; scratch[i + 1] = w >> 8; }
		f_write(&fl, scratch, 2048, &n);
	}
	f_close(&fl);
}

static void sk_poll(int now)
{
	static uint32_t t0;
	if (!(CORE_STAT & (1u << 14))) { t0 = 0; return; }
	if (!t0) t0 = millis() | 1;
	if (now || millis() - t0 > 3000) { sk_save(); t0 = 0; }
}

// ------------------------------------------------------------ the cartridge
static const char *basename_(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }
static int ext_is(const char *name, const char *ext) { const char *e = strrchr(name, '.'); return e && !strcasecmp(e, ext); }

static void core_stop(void)
{
	cfg_shadow &= ~CC_RUN;
	core_write();
	running = 0;
}

// The console clock for the game (the 7800's or the 2600's): clk_sys stops
// while it changes (clocks_a78.v), and this firmware with it
static void clock_for(int tia)
{
	if (!!(cfg_shadow & CC_2600) == tia && ((CORE_STAT2 >> 11) & 1) == (uint32_t)tia) return;
	cfg_shadow = (cfg_shadow & ~CC_2600) | (tia ? CC_2600 : 0);
	core_write();
	for (int i = 0; i < 50 && !(((CORE_STAT2 >> 10) & 1) && ((CORE_STAT2 >> 11) & 1) == (uint32_t)tia); i++) delay_ms(2);
}

// Loads a cartridge (.a78, .a26 or .bin) and starts it.  A 7800 one has
// the 128-byte header (bytes 1-9 "ATARI7800"), which says its size, bank
// switching, sound chips, controllers and region (Atari7800.sv's reading of
// it); anything else is a 2600 cartridge, whose bank switching detect2600
// works out from the bytes as they go into the SRAM.
static int game_start(const char *path)
{
	FIL fl; UINT n;
	uint8_t h[128];
	status_msg[0] = 0;
	if (f_open(&fl, path, FA_READ) != FR_OK) { strlcpy_(status_msg, "Can't open the file", sizeof(status_msg)); return 0; }
	uint32_t fsize = f_size(&fl);
	int a78 = 0;
	if (fsize >= 128 && f_read(&fl, h, 128, &n) == FR_OK && n == 128 && !memcmp(h + 1, "ATARI7800", 9)) a78 = 1;
	if (!a78 && ext_is(path, ".a78")) { f_close(&fl); strlcpy_(status_msg, "No 7800 header in the file", sizeof(status_msg)); return 0; }
	uint32_t size = a78 ? fsize - 128 : fsize;
	if (a78) {
		uint32_t hs = ((uint32_t)h[49] << 24) | ((uint32_t)h[50] << 16) | ((uint32_t)h[51] << 8) | h[52];
		if (hs && hs < size) size = hs;              // (the header's size may only make it smaller)
	}
	if (!size) { f_close(&fl); strlcpy_(status_msg, "The file is empty", sizeof(status_msg)); return 0; }
	if (size > 0x200000) { f_close(&fl); strlcpy_(status_msg, "Over 2 MB: too big", sizeof(status_msg)); return 0; }
	if (!a78) f_lseek(&fl, 0);

	hsc_poll(1);                                     // (the last game's scores first)
	sk_poll(1);
	core_stop();
	clock_for(!a78);
	is2600 = !a78;

	// the header, as Atari7800.sv takes it
	uint32_t c3 = 0, c4 = size & 0x7FFFFF;
	hsc_on = 0; hdr_irq = 0;
	if (a78) {
		uint32_t flags = ((uint32_t)h[53] << 8) | h[54];
		uint32_t mapper = h[0] >= 4 ? h[64] : 0;    // (a v4 header's mapper byte)
		// (0.19: 0.16 gave Impossible Mission the mirrored RAM of header bit 7
		// whatever its header said; its hang after the title was 0.18's RAM
		// read bug, and with that fixed the mirror corrupted its screen.  The
		// header is followed again.)
		if (h[0] >= 4 && (h[67] & 15)) {             // a v4 header's sound chips, over the v3 bits
			static const uint16_t pk[8] = { 0, 0x400, 0x40, 0x440, 0x8000, 0x0001, 0, 0 };
			flags = (flags & ~(0x0001u | 0x0040u | 0x0400u | 0x8000u | 0x0800u)) | pk[h[67] & 7] | ((h[67] & 8) ? 0x800u : 0);
		}
		hdr_irq = h[0] >= 4 ? (h[69] & 7) : 0;      // (a v4 header's interrupts)
		c3 = flags | (mapper << 16) | ((h[63] & 1) ? 1u << 24 : 0) | ((h[57] & 1) ? 1u << 25 : 0);
		c4 |= ((uint32_t)(h[55] & 15) << 23) | ((uint32_t)(h[56] & 15) << 27);
		hsc_on = hsc_mode == 1 || (hsc_mode == 0 && (h[58] || (h[63] & 1)));
		int pokeys = ((flags & 0x8041) ? 1 : 0) + ((flags & 0x400) ? 1 : 0);
		snprintf_(cart_info, sizeof(cart_info), "7800, %u KB%s%s%s", (unsigned)(size >> 10), pokeys == 2 ? ", 2 POKEYs" : pokeys ? ", POKEY" : "",
		          (flags & 0x800) ? ", YM2151" : "", hsc_on ? ", HSC" : "");
	}
	else snprintf_(cart_info, sizeof(cart_info), "2600, %u KB", (unsigned)(size >> 10));
	hdr_c3 = c3;
	CORE_CFG3 = c3;
	CORE_CFG4 = c4;

	// the ROM (with the load bit up: detect2600 sees the bytes), then the
	// cartridge's RAM cleared
	cfg_shadow &= ~(CC_BIOS | CC_HSC | CC_BIOSSIZE(3));
	cfg_shadow |= CC_DL;
	core_write();
	int ok = file_to_sram(&fl, SRAM_ROM, size);
	f_close(&fl);
	delay_ms(1);
	cfg_shadow &= ~CC_DL;
	core_write();
	if (!ok) { strlcpy_(status_msg, "Can't read the file", sizeof(status_msg)); return 0; }
	fill_sram(SRAM_RAM, 0x20000, 0);
	if (hsc_on) { hsc_load(); cfg_shadow |= CC_HSC; }
	if (a78 && use_bios && has_bios)
		cfg_shadow |= CC_BIOS | CC_BIOSSIZE(bios_bytes == 4096 ? 0 : bios_bytes == 16384 ? 1 : 2);
	switches_load();
	delay_ms(2);
	cfg_shadow |= CC_RUN;
	core_write();
	running = 1;
	strlcpy_(game, path, PATH_LEN);
	return 1;
}

static void console_reset(void)
{
	if (!running) { if (game[0]) game_start(game); return; }
	cfg_shadow &= ~CC_RUN; core_write();
	delay_ms(20);
	switches_load();
	cfg_shadow |= CC_RUN; core_write();
}

// ------------------------------------------------------------ file list
// (NEXTMegaCD's: only the lines on the screen are held, a window of WIN
// entries in the scratch buffer, so a folder can hold any number of files)
#define WIN  13
#define SLOT 130
#define SLOTP(i) ((char *)scratch + (i) * SLOT)
#define WKEY  SLOTP(WIN)
#define WCAND SLOTP(WIN + 1)
#define FNAME(n) (SLOTP((n) - menu_top) + 1)
#define ISDIR(n) (SLOTP((n) - menu_top)[0] < 2)
static int menu_mode, menu_sel, menu_top;
static int file_count, wn, wrank;
static uint8_t wmode, wkeyed;
static char cur_dir[128] = "/a7800";

static char *mk_entry(char *e, int cls, const char *name) { e[0] = cls; strlcpy_(e + 1, name, SLOT - 1); return e; }
static int ecmp(const char *a, const char *b) { return a[0] != b[0] ? a[0] - b[0] : strcasecmp(a + 1, b + 1); }

static void win_add(int cls, const char *name)
{
	char *c = mk_entry(WCAND, cls, name);
	int i;
	file_count++;
	if (wkeyed) {
		int d = ecmp(c, WKEY);
		if (wmode == 2 ? d >= 0 : wmode ? d < 0 : d <= 0) { if (wmode != 2) wrank++; return; }
	}
	if (wmode != 2) {
		for (i = wn; i > 0 && ecmp(c, SLOTP(i - 1)) < 0; i--) ;
		if (i >= WIN) return;
		if (wn < WIN) wn++;
		memmove(SLOTP(i + 1), SLOTP(i), (wn - 1 - i) * SLOT);
	}
	else {
		for (i = 0; i < wn && ecmp(c, SLOTP(i)) > 0; i++) ;
		if (wn < WIN) { memmove(SLOTP(i + 1), SLOTP(i), (wn - i) * SLOT); wn++; }
		else { if (!i) return; i--; memmove(SLOTP(0), SLOTP(1), i * SLOT); }
	}
	memcpy(SLOTP(i), c, SLOT);
}

static int at_root(const char *p)
{
	if (p[0] && p[1] == ':') p += 2;
	return !p[0] || !strcmp(p, "/");
}
static int is_card_name(const char *n) { return n[0] >= '0' && n[0] < '0' + FF_VOLUMES && n[1] == ':' && !n[2]; }
static const char *drive_name(const char *n)
{
	static char b[16];
	int v = n[0] - '0';
	if (v < 2) snprintf_(b, sizeof(b), "SD card %d", v);
	else snprintf_(b, sizeof(b), "SD%d part %d", VolToPart[v].pd, VolToPart[v].pt);
	return b;
}

static int ext_ok(const char *name) { return ext_is(name, ".a78") || ext_is(name, ".a26") || ext_is(name, ".bin"); }

static void win_load(const char *key, int mode)
{
	DIR d; FILINFO fi;
	wkeyed = key != 0; wmode = mode;
	if (key) memmove(WKEY, key, SLOT);
	file_count = wn = wrank = 0;
	if (!at_root(cur_dir)) win_add(0, "..");
	else {
		int here = (cur_dir[0] && cur_dir[1] == ':') ? cur_dir[0] - '0' : home_card;
		for (int v = 0; v < FF_VOLUMES; v++)
			if (card_ok[v] && v != here) { char dn[3] = { '0' + v, ':', 0 }; win_add(0, dn); }
	}
	if (f_opendir(&d, cur_dir[0] ? cur_dir : "/") != FR_OK) return;
	while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) {
		if (fi.fattrib & (AM_HID | AM_SYS)) continue;
		int dir = (fi.fattrib & AM_DIR) != 0;
		if (!dir && !ext_ok(fi.fname)) continue;
		win_add(dir ? 1 : 2, fi.fname);
	}
	f_closedir(&d);
}

static void win_start(const char *name)
{
	if (name) {
		win_load(mk_entry(WKEY, 2, name), 1);
		menu_top = wrank;
		if (wn) { menu_sel = menu_top; return; }
	}
	win_load(0, 0);
	menu_sel = menu_top = 0;
}

// ------------------------------------------------------------ menu
enum { M_MAIN, M_FILES, M_SWITCH, M_MACH, M_CTRL, M_PORTS, M_VIDEO, M_SOUND, M_KEYS };
// the Keyboard page: whose keys, their jobs, Default keys, Back
enum { KI_WHO, KI_A0, KI_DEFAULT = KI_A0 + 6, KI_BACK, KEYS_ITEMS };
static uint8_t kwho;             // 0 player 1, 1 player 2, 2 the console
static uint8_t klearn;           // a job waits for its key
static int kjobs(void) { return kwho == 2 ? 5 : 6; }
static int kidx(int a) { return kwho == 2 ? KM_CON + a : kwho * 6 + a; }
enum { MI_CART, MI_RESET, MI_SWITCH, MI_MACH, MI_CTRL, MI_KEYS, MI_PORTS, MI_VIDEO, MI_SOUND, MI_AUTO, MI_EXIT, MAIN_ITEMS };
enum { WI_LDIFF, WI_RDIFF, WI_BW, WI_BACK, SWITCH_ITEMS };
enum { HI_REGION, HI_BIOS, HI_HSC, HI_POKEY2, HI_IRQ, HI_BANK, HI_BLEND, HI_PALETTE, HI_OVERSCAN, HI_CLEAR, HI_PAUSE, HI_BACK, MACH_ITEMS };
enum { CI_MDPAD, CI_SWAP, CI_JOB0, CI_DEFAULT = CI_JOB0 + 7, CI_BACK, CTRL_ITEMS };
enum { PI_PORT1, PI_PORT2, PI_SWAP1, PI_SWAP2, PI_GUN, PI_AIM, PI_BACK, PORTS_ITEMS };
enum { VI_HDMI, VI_SHAPE, VI_SHARP, VI_SCAN, VI_CBLEND, VI_576, VI_VGA, VI_HX, VI_HY, VI_RX, VI_RY, VI_BACK, VIDEO_ITEMS };
enum { SI_STEREO, SI_TIA, SI_POKEYS, SI_LOWPASS, SI_AUDIO, SI_BACK, SOUND_ITEMS };

static int scroll_t, scroll_on;
static int learning;              // the Controls page waits for a pad button
static const char *scrolled(const char *s, int room)
{
	int max = (int)strlen(s) - room;
	if (max <= 0) return s;
	scroll_on = 1;
	if (scroll_t > max + 10) scroll_t = 0;
	int pos = scroll_t < 5 ? 0 : scroll_t - 5;
	return s + (pos > max ? max : pos);
}

static void draw_title(const char *page)
{
	char line[40];
	const char *m = !running ? "" : is2600 ? "2600" : "7800";
	snprintf_(line, sizeof(line), " %s", page ? page : VERSION);
	int n = strlen(line), at = OSD_COLS - (int)strlen(m) - 1;
	if (n < at) { while (n < at) line[n++] = ' '; line[n] = 0; strlcat_(line, m, sizeof(line)); }
	osd_print(0, line, 0);
	osd_style(0, ST_TITLE);
}

static void draw_footer(const char *text, int warn)
{
	char line[40];
	snprintf_(line, sizeof(line), " %s", text);
	osd_print(15, line, 0);
	osd_style(15, warn ? ST_WARN : ST_FOOT);
}

static const char *const scan_names[4] = { "off", "light (25%)", "medium (50%)", "dark (75%)" };
static const char *const region_names[3] = { "automatic", "NTSC", "PAL" };
static const char *const hsc_names[3] = { "automatic", "on", "off" };
static const char *const pal_names[3] = { "warm", "cool", "hot" };
static const char *const port_names[6] = { "as the game says", "joystick", "paddles", "light gun", "trakball", "SaveKey" };
static const char *const gun_names[4] = { "small", "medium", "big", "none" };
// the 2600 bank switching schemes, in detect2600.sv's order (0: detected,
// or the plain 2K / 4K cartridge when detect2600 found it); DPC+, CDF and
// BUS (ARM cartridges) are left out of the menu's list
static const char *const bank_names[32] = { "automatic", "F8", "F6", "FE", "E0", "3F", "F4", "P2", "FA", "CV", "2K", "UA", "E7", "F0",
	"32", "AR", "3E", "SB", "WD", "EF", "JANE", "DPC+", "CTY", "CDF", "BUS", "FA2", "0840", "FC", "DF/BF", "Multi 2K", "Multi 4K", "Multi 8K" };
static int bank_ok(int b) { return b != 21 && b != 23 && b != 24; }
static const char *const lp_names[3] = { "off", "light", "strong" };
static const char *const btn_names[8] = { "B", "C", "Z", "Y", "X", "A", "Start", "Mode" };
static const char *const job_names[JOBS] = { "none", "Fire 1", "Fire 2", "Pause / B&W", "Select", "Reset", "Left difficulty", "Right difficulty" };
// the Controls page's jobs, in the order shown
static const uint8_t ctrl_job[7] = { J_FIRE1, J_FIRE2, J_PAUSE, J_SELECT, J_RESET, J_LDIFF, J_RDIFF };

// the buttons with a job, as text ("B", "B, A", or "none")
static const char *job_buttons(int j)
{
	static char b[24];
	b[0] = 0;
	for (int i = 0; i < 8; i++)
		if (job[i] == j && (mdpad || i < 2)) { if (b[0]) strlcat_(b, ", ", sizeof(b)); strlcat_(b, btn_names[i], sizeof(b)); }
	return b[0] ? b : "none";
}

static void draw_menu(void)
{
	char v[40];
	osd_clear();
	scroll_on = 0;
	if (menu_mode == M_MAIN) {
		draw_title(0);
		for (int i = 0; i < MAIN_ITEMS; i++) {
			int sel = i == menu_sel, l = 1 + i;
			switch (i) {
			case MI_CART: {
				const char *g = game[0] ? basename_(game) : "load one";
				osd_item(l, IC_FILE, "Cartridge", sel ? scrolled(g, 18) : g, sel, 0);
				break; }
			case MI_RESET:  osd_item(l, IC_RESET, "Reset the console", 0, sel, 0); break;
			case MI_SWITCH: osd_item(l, IC_MACHINE, "Console switches", 0, sel, 0); break;
			case MI_MACH:   osd_item(l, IC_CHIPSET, "Machine", 0, sel, 0); break;
			case MI_CTRL:   osd_item(l, IC_JOYSTICK, "Controls", 0, sel, 0); break;
			case MI_KEYS:   osd_item(l, IC_KEYBOARD, "Keyboard", 0, sel, 0); break;
			case MI_PORTS:  osd_item(l, IC_JOYSTICK, "Ports", 0, sel, 0); break;
			case MI_VIDEO:  osd_item(l, IC_VIDEO, "Picture", 0, sel, 0); break;
			case MI_SOUND:  osd_item(l, IC_AUDIO, "Sound", 0, sel, 0); break;
			case MI_AUTO:   osd_item(l, IC_TRACK, "At start", autoload ? "the last game" : "this menu", sel, 1); break;
			case MI_EXIT:   osd_item(l, IC_EXIT, "Exit menu", 0, sel, 0); break;
			}
		}
		if (running && cart_info[0]) { osd_print(1 + MAIN_ITEMS + 1, cart_info, 0); osd_style(1 + MAIN_ITEMS + 1, ST_DIM); }
		osd_rule(1 + MI_RESET); osd_rule(1 + MI_SOUND); osd_rule(1 + MI_AUTO);
		if (!sd_mounted) draw_footer("No SD card (FAT32 or exFAT)", 1);
		else if (status_msg[0]) draw_footer(status_msg, 1);
		else if (menu_sel == MI_AUTO) draw_footer("\x1e \x1f change   Esc close", 0);
		else draw_footer("Enter select   Esc close", 0);
	}
	else if (menu_mode == M_SWITCH) {
		draw_title("Console switches");
		osd_item(1 + WI_LDIFF, IC_MACHINE, "Left difficulty", ldiff_a ? "A (pro)" : "B (novice)", menu_sel == WI_LDIFF, 1);
		osd_item(1 + WI_RDIFF, IC_MACHINE, "Right difficulty", rdiff_a ? "A (pro)" : "B (novice)", menu_sel == WI_RDIFF, 1);
		osd_item(1 + WI_BW,    IC_VIDEO, "TV type (2600)", bw ? "black & white" : "colour", menu_sel == WI_BW, 1);
		osd_item(1 + WI_BACK,  IC_EXIT, "Back", 0, menu_sel == WI_BACK, 0);
		osd_rule(1 + WI_BW);
		draw_footer(menu_sel == WI_BACK ? "Enter select   Esc back" : "\x1e \x1f change   Esc back", 0);
	}
	else if (menu_mode == M_MACH) {
		draw_title("Machine");
		osd_item(1 + HI_REGION,  IC_MACHINE, "Region", region_names[region], menu_sel == HI_REGION, 1);
		osd_item(1 + HI_BIOS,    IC_KICK, "7800 BIOS", !has_bios ? "(no boot0.rom)" : use_bios ? "on" : "off (skipped)", menu_sel == HI_BIOS, has_bios);
		if (!has_bios) osd_style(1 + HI_BIOS, ST_DIM);
		osd_item(1 + HI_HSC,     IC_RAM, "High Score Cart", hsc_names[hsc_mode], menu_sel == HI_HSC, 1);
		osd_item(1 + HI_POKEY2,  IC_AUDIO, "POKEY at $440", pokey2_mode ? "always on" : "automatic", menu_sel == HI_POKEY2, 1);
		osd_item(1 + HI_IRQ,     IC_CHIPSET, "Sound chip IRQs", hsc_names[pokey_irq_mode], menu_sel == HI_IRQ, 1);
		if (bank) strlcpy_(v, bank_names[bank & 31], sizeof(v));
		else if (running && is2600) {
			int det = (CORE_STAT >> 8) & 63;
			snprintf_(v, sizeof(v), "auto (%s)", det == 0 ? "4K" : det < 32 ? bank_names[det] : "?");
		}
		else strlcpy_(v, "automatic", sizeof(v));
		osd_item(1 + HI_BANK,    IC_CHIPSET, "2600 cartridge type", v, menu_sel == HI_BANK, 1);
		osd_item(1 + HI_BLEND,   IC_VIDEO, "Flicker blend (2600)", blend ? "on" : "off", menu_sel == HI_BLEND, 1);
		osd_item(1 + HI_PALETTE, IC_VIDEO, "Palette", pal_names[palette], menu_sel == HI_PALETTE, 1);
		osd_item(1 + HI_OVERSCAN, IC_VIDEO, "Overscan (7800)", overscan ? "shown" : "hidden", menu_sel == HI_OVERSCAN, 1);
		osd_item(1 + HI_CLEAR,   IC_RAM, "RAM at start", clear_rand ? "random" : "zero", menu_sel == HI_CLEAR, 1);
		osd_item(1 + HI_PAUSE,   IC_MACHINE, "Pause with the menu", pause_menu ? "on" : "off", menu_sel == HI_PAUSE, 1);
		osd_item(1 + HI_BACK,    IC_EXIT, "Back", 0, menu_sel == HI_BACK, 0);
		osd_rule(1 + HI_BANK); osd_rule(1 + HI_PAUSE);
		if (status_msg[0]) draw_footer(status_msg, 1);
		else draw_footer(menu_sel == HI_BIOS || menu_sel == HI_HSC || menu_sel == HI_REGION || menu_sel == HI_BANK || menu_sel == HI_CLEAR ? "Restarts the game" :
		                 menu_sel == HI_BACK ? "Enter select   Esc back" : "\x1e \x1f change   Esc back", 0);
	}
	else if (menu_mode == M_CTRL) {
		draw_title("Controls");
		osd_item(1 + CI_MDPAD, IC_JOYSTICK, "Mega Drive pads", mdpad ? "on" : "off", menu_sel == CI_MDPAD, 1);
		osd_item(1 + CI_SWAP,  IC_JOYSTICK, "Player 1", joyswap ? "right port" : "left port", menu_sel == CI_SWAP, 1);
		for (int i = 0; i < 7; i++) {
			int sel = menu_sel == CI_JOB0 + i;
			osd_item(1 + CI_JOB0 + i, IC_KEYBOARD, job_names[ctrl_job[i]], (sel && learning) ? "press a button" : job_buttons(ctrl_job[i]), sel, 0);
		}
		osd_item(1 + CI_DEFAULT, IC_RESET, "Default buttons", 0, menu_sel == CI_DEFAULT, 0);
		osd_item(1 + CI_BACK, IC_EXIT, "Back", 0, menu_sel == CI_BACK, 0);
		osd_rule(1 + CI_SWAP); osd_rule(1 + CI_JOB0 + 6);
		{   // (0.7) the pads' buttons as the core reads them, live: B C Z Y X A Start Mode
			uint32_t raw = JOY_RAW;
			char t[32];
			int n = 0;
			for (int p = 0; p < 2; p++) {
				uint32_t j = p ? (raw >> 11) & 0x3F : raw & 0x3F;
				uint32_t e = p ? (raw >> 17) & 0x1F : (raw >> 6) & 0x1F;
				uint32_t m = p ? (raw >> 23) & 1 : (raw >> 22) & 1;
				uint32_t b = ((j >> 4) & 3) | (e << 2) | (m << 7);
				t[n++] = p ? ' ' : 'P'; if (!p) { t[n++] = 'a'; t[n++] = 'd'; t[n++] = 's'; }
				t[n++] = ' '; t[n++] = '1' + p; t[n++] = ' ';
				for (int i = 0; i < 8; i++) t[n++] = (b >> i) & 1 ? "BCZYXASM"[i] : '.';
			}
			t[n] = 0;
			osd_item(13, 0, t, 0, 0, 0);
			osd_style(13, ST_DIM);
		}
		draw_footer(learning ? "Press the pad button for this" :
		            menu_sel >= CI_JOB0 && menu_sel < CI_DEFAULT ? "Enter, press a button  \x1e none" :
		            menu_sel >= CI_DEFAULT ? "Enter select   Esc back" : "\x1e \x1f change   Esc back", 0);
	}
	else if (menu_mode == M_KEYS) {
		static const char *const who_names[3] = { "player 1", "player 2", "the console" };
		static const char *const pjob[6] = { "Up", "Down", "Left", "Right", "Fire 1", "Fire 2" };
		static const char *const cjob[5] = { "Select", "Reset", "Pause / B&W", "Left difficulty", "Right difficulty" };
		draw_title("Keyboard");
		osd_item(1 + KI_WHO, IC_KEYBOARD, "Keys for", who_names[kwho], menu_sel == KI_WHO, 1);
		for (int a = 0; a < kjobs(); a++) {
			int sel = menu_sel == KI_A0 + a;
			char kn[12];
			input_key_name(keys[kidx(a)], kn);
			osd_item(1 + KI_A0 + a, IC_KEYBOARD, kwho == 2 ? cjob[a] : pjob[a], (sel && klearn) ? "press a key" : kn, sel, 0);
		}
		osd_item(1 + KI_DEFAULT, IC_RESET, "Default keys", 0, menu_sel == KI_DEFAULT, 0);
		osd_item(1 + KI_BACK, IC_EXIT, "Back", 0, menu_sel == KI_BACK, 0);
		osd_rule(1 + KI_WHO); osd_rule(1 + KI_A0 + 5);
		draw_footer(klearn ? "Press a key  (Esc cancel, Bksp none)" :
		            menu_sel == KI_WHO ? "\x1e \x1f change   Esc back" :
		            menu_sel < KI_DEFAULT ? "Enter, then press the key" : "Enter select   Esc back", 0);
	}
	else if (menu_mode == M_PORTS) {
		draw_title("Ports");
		osd_item(1 + PI_PORT1, IC_JOYSTICK, "Port 1", port_names[port_ctl[0]], menu_sel == PI_PORT1, 1);
		osd_item(1 + PI_PORT2, IC_JOYSTICK, "Port 2", port_names[port_ctl[1]], menu_sel == PI_PORT2, 1);
		osd_item(1 + PI_SWAP1, IC_JOYSTICK, "Port 1 paddles", pd_swap[0] ? "A, B swapped" : "A, B", menu_sel == PI_SWAP1, 1);
		osd_item(1 + PI_SWAP2, IC_JOYSTICK, "Port 2 paddles", pd_swap[1] ? "A, B swapped" : "A, B", menu_sel == PI_SWAP2, 1);
		osd_item(1 + PI_GUN,   IC_VIDEO, "Light gun crosshair", gun_names[gun_size & 3], menu_sel == PI_GUN, 1);
		{
			char av[6];
			int a = gun_tune - 2;
			if (a) snprintf_(av, sizeof(av), "%c%d", a > 0 ? '+' : '-', a > 0 ? a : -a); else strlcpy_(av, "0", sizeof(av));
			osd_item(1 + PI_AIM, IC_VIDEO, "Light gun aim", av, menu_sel == PI_AIM, 1);
		}
		osd_item(1 + PI_BACK,  IC_EXIT, "Back", 0, menu_sel == PI_BACK, 0);
		osd_rule(1 + PI_PORT2); osd_rule(1 + PI_AIM);
		osd_print(9, " Paddles: the d-pad or the mouse", 0); osd_style(9, ST_DIM);
		osd_print(10, " Light gun, trakball: the mouse", 0); osd_style(10, ST_DIM);
		draw_footer(menu_sel == PI_BACK ? "Enter select   Esc back" : "\x1e \x1f change   Esc back", 0);
	}
	else if (menu_mode == M_VIDEO) {
		int rgb = vga_rgb(), m720 = hdmi720 && !rgb;
		draw_title("Picture");
		osd_item(1 + VI_HDMI, IC_VIDEO, "HDMI video", rgb ? "480p (VGA is 15 kHz)" : hdmi720 ? "720p (VGA off)" : "480p", menu_sel == VI_HDMI, !rgb);
		if (rgb) osd_style(1 + VI_HDMI, ST_DIM);
		osd_item(1 + VI_SHAPE, IC_VIDEO, "Shape", m720 ? (aspect43 ? "TV (4:3)" : "wide") : "(720p only)", menu_sel == VI_SHAPE, m720);
		if (!m720) osd_style(1 + VI_SHAPE, ST_DIM);
		osd_item(1 + VI_SHARP, IC_VIDEO, "Pixels", m720 ? (sharp ? "sharp (whole)" : "smooth") : "(720p only)", menu_sel == VI_SHARP, m720);
		if (!m720) osd_style(1 + VI_SHARP, ST_DIM);
		osd_item(1 + VI_SCAN, IC_VIDEO, "Scanlines", scan_names[scanlines & 3], menu_sel == VI_SCAN, 1);
		osd_item(1 + VI_CBLEND, IC_VIDEO, "Composite blend", cblend ? "on" : "off", menu_sel == VI_CBLEND, 1);
		osd_item(1 + VI_576, IC_VIDEO, "PAL games", pal576 ? "576p 50 Hz (480p)" : "as NTSC", menu_sel == VI_576, 1);
		osd_item(1 + VI_VGA, IC_VIDEO, "VGA", vga_mode == 1 ? "31 kHz" : vga_mode == 2 ? "15 kHz RGB" : rgb ? "as Next: RGB" : "as Next: 31 kHz", menu_sel == VI_VGA, 1);
		{
			static const char *const pos_lbl[4] = { "HDMI left-right", "HDMI up-down", "RGB left-right", "RGB up-down" };
			for (int i = 0; i < 4; i++) {
				char pv[8];
				int n = pos[i] - 50;
				if (n) snprintf_(pv, sizeof(pv), "%c%d", n > 0 ? '+' : '-', n > 0 ? n : -n); else strlcpy_(pv, "0", sizeof(pv));
				osd_item(1 + VI_HX + i, IC_VIDEO, pos_lbl[i], pv, menu_sel == VI_HX + i, 1);
				if (i >= 2 && !rgb && menu_sel != VI_HX + i) osd_style(1 + VI_HX + i, ST_DIM);   // (RGB's: in use with 15 kHz)
			}
		}
		osd_item(1 + VI_BACK, IC_EXIT, "Back", 0, menu_sel == VI_BACK, 0);
		osd_rule(1 + VI_576); osd_rule(1 + VI_VGA); osd_rule(1 + VI_RY);
		snprintf_(v, sizeof(v), "%s   (%u lines a frame)", menu_sel == VI_BACK ? "Esc back" : "\x1e \x1f change", (unsigned)(CORE_STAT2 & 0x3FF));
		draw_footer(v, 0);
	}
	else if (menu_mode == M_SOUND) {
		draw_title("Sound");
		osd_item(1 + SI_STEREO,  IC_AUDIO, "Sound", mono ? "mono" : "stereo", menu_sel == SI_STEREO, 1);
		osd_item(1 + SI_TIA,     IC_AUDIO, "TIA voices", tia_stereo ? "left and right" : "in the middle", menu_sel == SI_TIA, 1);
		osd_item(1 + SI_POKEYS,  IC_AUDIO, "Two POKEYs", pokey_mix ? "in the middle" : "left and right", menu_sel == SI_POKEYS, 1);
		osd_item(1 + SI_LOWPASS, IC_AUDIO, "Low-pass filter", lp_names[lowpass], menu_sel == SI_LOWPASS, 1);
		osd_item(1 + SI_AUDIO,   IC_AUDIO, "HDMI audio", hdmi_audio ? "on" : "off (DVI)", menu_sel == SI_AUDIO, 1);
		osd_item(1 + SI_BACK,    IC_EXIT, "Back", 0, menu_sel == SI_BACK, 0);
		osd_rule(1 + SI_AUDIO);
		draw_footer(menu_sel == SI_BACK ? "Enter select   Esc back" : "\x1e \x1f change   Esc back", 0);
	}
	else {
		draw_title("Choose a cartridge");
		for (int i = 0; i < 13; i++) {
			int n = menu_top + i;
			if (i >= wn) break;
			const char *ic = ISDIR(n) ? (strcmp(FNAME(n), "..") ? IC_FOLDER : IC_PARENT) : IC_FILE;
			const char *nm = !strcmp(FNAME(n), "..") ? "Parent folder" : is_card_name(FNAME(n)) ? drive_name(FNAME(n)) : FNAME(n);
			if (n == menu_sel) { strlcpy_(v, scrolled(nm, 28), 29); nm = v; }
			osd_item(2 + i, ic, nm, 0, n == menu_sel, 0);
		}
		osd_scrollbar(2, 13, menu_top, 13, file_count);
		snprintf_(v, sizeof(v), " %s", cur_dir[0] ? cur_dir : "/");
		osd_print(1, v, 0);
		osd_style(1, ST_DIM);
		osd_rule(1);
		if (!file_count) osd_item(3, 0, "No cartridges here", 0, 0, 0);
		draw_footer(".a78 (7800), .a26 and .bin (2600)", 0);
	}
	osd_update();
}

static void menu_open(void)
{
	input_release_all();
	if (running) switches_read();
	menu_mode = M_MAIN; menu_sel = 0; learning = 0;
	osd_show(1);
	core_write();               // (the pads held off)
	hsc_poll(1);                // (a High Score Cartridge's new scores to the card)
	sk_poll(1);
	draw_menu();
}

static void menu_close(void)
{
	learning = 0;
	input_pad_learn(0);
	klearn = 0; input_learn_key(0);
	osd_show(0);
	input_pads_hold();          // (the pads kept from the game until every button is up: the press that closed the menu does nothing there)
	core_write();
}

static void open_files(void)
{
	menu_mode = M_FILES;
	if (game[0]) {
		strlcpy_(cur_dir, game, sizeof(cur_dir));
		char *s = strrchr(cur_dir, '/'); if (s) *s = 0; else cur_dir[0] = 0;
		DIR d; if (f_opendir(&d, cur_dir[0] ? cur_dir : "/") != FR_OK) strcpy(cur_dir, "/a7800"); else f_closedir(&d);
	}
	win_start(game[0] ? basename_(game) : 0);
}

static int step3(int v, int k) { return (v + (k == MK_LEFT ? 2 : 1)) % 3; }

static __attribute__((noinline)) void menu_key(int k)
{
	scroll_t = 0;
	if (menu_mode == M_MAIN) {
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + MAIN_ITEMS - 1) % MAIN_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % MAIN_ITEMS; break;
		case MK_ESC: case MK_BACK: menu_close(); return;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			status_msg[0] = 0;
			switch (menu_sel) {
			case MI_CART:   if (k != MK_LEFT) open_files(); break;
			case MI_RESET:  if (k == MK_ENTER) { console_reset(); menu_close(); return; } break;
			case MI_SWITCH: if (k != MK_LEFT) { menu_mode = M_SWITCH; menu_sel = 0; } break;
			case MI_MACH:   if (k != MK_LEFT) { menu_mode = M_MACH; menu_sel = 0; } break;
			case MI_CTRL:   if (k != MK_LEFT) { menu_mode = M_CTRL; menu_sel = 0; } break;
			case MI_KEYS:   if (k != MK_LEFT) { menu_mode = M_KEYS; menu_sel = 0; } break;
			case MI_PORTS:  if (k != MK_LEFT) { menu_mode = M_PORTS; menu_sel = 0; } break;
			case MI_VIDEO:  if (k != MK_LEFT) { menu_mode = M_VIDEO; menu_sel = 0; } break;
			case MI_SOUND:  if (k != MK_LEFT) { menu_mode = M_SOUND; menu_sel = 0; } break;
			case MI_AUTO:   autoload = !autoload; cfg_save(); break;
			case MI_EXIT:   if (k == MK_ENTER) { menu_close(); return; } break;
			}
			break;
		}
	}
	else if (menu_mode == M_SWITCH) {
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + SWITCH_ITEMS - 1) % SWITCH_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % SWITCH_ITEMS; break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_SWITCH; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			switch (menu_sel) {
			case WI_LDIFF: ldiff_a = !ldiff_a; break;
			case WI_RDIFF: rdiff_a = !rdiff_a; break;
			case WI_BW:    bw = !bw; break;
			case WI_BACK:  if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_SWITCH; } break;
			}
			switches_load(); cfg_save();
			break;
		}
	}
	else if (menu_mode == M_MACH) {
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + MACH_ITEMS - 1) % MACH_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % MACH_ITEMS; break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_MACH; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER: {
			int restart = 0;
			status_msg[0] = 0;
			switch (menu_sel) {
			case HI_REGION:  region = step3(region, k); restart = 1; break;
			case HI_BIOS:    if (has_bios) { use_bios = !use_bios; restart = running && !is2600; } break;
			case HI_HSC:     hsc_mode = step3(hsc_mode, k); restart = running && !is2600; break;
			case HI_POKEY2:  pokey2_mode = !pokey2_mode; break;
			case HI_IRQ:     pokey_irq_mode = step3(pokey_irq_mode, k); break;
			case HI_BANK: {
				int b = bank;
				do b = (b + (k == MK_LEFT ? 31 : 1)) % 32; while (!bank_ok(b));
				bank = b; restart = running && is2600; break; }
			case HI_BLEND:   blend = !blend; break;
			case HI_PALETTE: palette = step3(palette, k); break;
			case HI_OVERSCAN: overscan = !overscan; break;
			case HI_CLEAR:   clear_rand = !clear_rand; restart = running; break;
			case HI_PAUSE:   pause_menu = !pause_menu; break;
			case HI_BACK:    if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_MACH; } break;
			}
			core_write(); cfg_save();
			if (restart && running) { draw_footer("Starting...", 0); osd_update(); game_start(game); }
			break; }
		}
	}
	else if (menu_mode == M_CTRL) {
		if (learning) {
			if (k == MK_ESC || k == MK_BACK) { learning = 0; input_pad_learn(0); }
			draw_menu();
			return;
		}
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + CTRL_ITEMS - 1) % CTRL_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % CTRL_ITEMS; break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_CTRL; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			if (menu_sel == CI_MDPAD)      mdpad = !mdpad;
			else if (menu_sel == CI_SWAP)  joyswap = !joyswap;
			else if (menu_sel >= CI_JOB0 && menu_sel < CI_DEFAULT) {
				int j = ctrl_job[menu_sel - CI_JOB0];
				if (k == MK_ENTER) { learning = 1; input_pad_learn(1); }
				else if (k == MK_LEFT) for (int b = 0; b < 8; b++) if (job[b] == j) job[b] = J_NONE;
			}
			else if (menu_sel == CI_DEFAULT) { if (k == MK_ENTER) memcpy(job, job_default, sizeof(job)); }
			else if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_CTRL; }
			core_write(); cfg_save();
			break;
		}
	}
	else if (menu_mode == M_KEYS) {
		if (klearn) return;                          // (the key comes by keys_poll)
		switch (k) {
		case MK_UP:   do menu_sel = (menu_sel + KEYS_ITEMS - 1) % KEYS_ITEMS; while (menu_sel >= KI_A0 + kjobs() && menu_sel < KI_DEFAULT); break;
		case MK_DOWN: do menu_sel = (menu_sel + 1) % KEYS_ITEMS; while (menu_sel >= KI_A0 + kjobs() && menu_sel < KI_DEFAULT); break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_KEYS; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			if (menu_sel == KI_WHO) kwho = (kwho + (k == MK_LEFT ? 2 : 1)) % 3;
			else if (menu_sel < KI_DEFAULT) { if (k == MK_ENTER) { klearn = 1; input_learn_key(1); } }
			else if (menu_sel == KI_DEFAULT) {
				if (k == MK_ENTER) { memcpy(keys, keys_default, sizeof(keys)); input_keymap(keys); cfg_save(); }
			}
			else if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_KEYS; }
			break;
		}
	}
	else if (menu_mode == M_PORTS) {
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + PORTS_ITEMS - 1) % PORTS_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % PORTS_ITEMS; break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_PORTS; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			switch (menu_sel) {
			case PI_PORT1: port_ctl[0] = (port_ctl[0] + (k == MK_LEFT ? 5 : 1)) % 6; break;
			case PI_PORT2: port_ctl[1] = (port_ctl[1] + (k == MK_LEFT ? 5 : 1)) % 6; break;
			case PI_SWAP1: pd_swap[0] = !pd_swap[0]; break;
			case PI_SWAP2: pd_swap[1] = !pd_swap[1]; break;
			case PI_GUN:   gun_size = (gun_size + (k == MK_LEFT ? 3 : 1)) & 3; break;
			case PI_AIM:   if (k == MK_ENTER) gun_tune = 2; else if (k == MK_LEFT) { if (gun_tune) gun_tune--; } else if (gun_tune < 7) gun_tune++; break;
			case PI_BACK:  if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_PORTS; } break;
			}
			core_write(); cfg_save();
			break;
		}
	}
	else if (menu_mode == M_VIDEO) {
		int d = k == MK_LEFT ? -1 : 1, rgb = vga_rgb();
		switch (k) {
		case MK_UP:   do menu_sel = (menu_sel + VIDEO_ITEMS - 1) % VIDEO_ITEMS;
		              while ((menu_sel == VI_HDMI && rgb) || ((menu_sel == VI_SHAPE || menu_sel == VI_SHARP) && (rgb || !hdmi720))); break;
		case MK_DOWN: do menu_sel = (menu_sel + 1) % VIDEO_ITEMS;
		              while ((menu_sel == VI_HDMI && rgb) || ((menu_sel == VI_SHAPE || menu_sel == VI_SHARP) && (rgb || !hdmi720))); break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_VIDEO; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			switch (menu_sel) {
			case VI_HDMI:   if (!rgb) hdmi720 = !hdmi720; break;
			case VI_SHAPE:  if (hdmi720 && !rgb) aspect43 = !aspect43; break;
			case VI_SHARP:  if (hdmi720 && !rgb) sharp = !sharp; break;
			case VI_SCAN:   scanlines = (scanlines + d) & 3; break;
			case VI_CBLEND: cblend = !cblend; break;
			case VI_576:    pal576 = !pal576; break;
			case VI_VGA:    vga_mode = step3(vga_mode, k); break;
			case VI_HX: case VI_HY: case VI_RX: case VI_RY: {   // (Enter: back to the middle)
				uint8_t *q = &pos[menu_sel - VI_HX];
				if (k == MK_ENTER) *q = 50; else if (k == MK_LEFT) { if (*q) (*q)--; } else if (*q < 100) (*q)++;
				break; }
			case VI_BACK:   if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_VIDEO; } break;
			}
			set_video(); cfg_save();
			break;
		}
	}
	else if (menu_mode == M_SOUND) {
		switch (k) {
		case MK_UP:   menu_sel = (menu_sel + SOUND_ITEMS - 1) % SOUND_ITEMS; break;
		case MK_DOWN: menu_sel = (menu_sel + 1) % SOUND_ITEMS; break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_SOUND; break;
		case MK_LEFT: case MK_RIGHT: case MK_ENTER:
			switch (menu_sel) {
			case SI_STEREO:  mono = !mono; break;
			case SI_TIA:     tia_stereo = !tia_stereo; break;
			case SI_POKEYS:  pokey_mix = !pokey_mix; break;
			case SI_LOWPASS: lowpass = step3(lowpass, k); break;
			case SI_AUDIO:   hdmi_audio = !hdmi_audio; set_video(); break;
			case SI_BACK:    if (k == MK_ENTER) { menu_mode = M_MAIN; menu_sel = MI_SOUND; } break;
			}
			core_write(); cfg_save();
			break;
		}
	}
	else {
		switch (k) {
		case MK_UP:
			if (menu_sel <= 0) break;
			if (--menu_sel < menu_top) {
				int e = menu_top + wn - 1;
				win_load(SLOTP(wn - 1), 2); menu_top = e - wn;
				if (wn < WIN) { win_load(0, 0); menu_top = 0; }
			}
			break;
		case MK_DOWN:
			if (menu_sel >= file_count - 1) break;
			if (++menu_sel >= menu_top + wn) { win_load(SLOTP(0), 0); menu_top++; }
			break;
		case MK_LEFT:
			if (menu_top < WIN) win_start(0);
			else { win_load(SLOTP(0), 2); menu_top -= wn; menu_sel = menu_top; }
			break;
		case MK_RIGHT:
			if (menu_top + wn < file_count) { menu_top += wn; win_load(SLOTP(wn - 1), 0); menu_sel = menu_top; }
			else if (file_count) menu_sel = file_count - 1;
			break;
		case MK_ESC: case MK_BACK: menu_mode = M_MAIN; menu_sel = MI_CART; break;
		case MK_ENTER:
			if (!file_count) break;
			if (ISDIR(menu_sel)) {
				if (!strcmp(FNAME(menu_sel), "..")) { char *s = strrchr(cur_dir, '/'); if (s) *s = 0; }
				else if (is_card_name(FNAME(menu_sel))) strlcpy_(cur_dir, FNAME(menu_sel), sizeof(cur_dir));
				else { strlcat_(cur_dir, "/", sizeof(cur_dir)); strlcat_(cur_dir, FNAME(menu_sel), sizeof(cur_dir)); }
				win_start(0);
			}
			else {
				static char path[PATH_LEN];
				snprintf_(path, sizeof(path), "%s/%s", cur_dir, FNAME(menu_sel));
				draw_footer("Loading...", 0); osd_update();
				menu_mode = M_MAIN; menu_sel = MI_CART;
				if (strcmp(path, game)) bank = 0;   // (a cartridge type chosen by hand is for that game)
				if (game_start(path)) { cfg_save(); menu_close(); return; }
			}
			break;
		default:
			if (k > 0 && k < 0x100) { char l[2] = { (char)k, 0 }; win_start(l); }
			break;
		}
	}
	draw_menu();
}

// The menu with a joystick: directions move (repeating while held),
// fire 1 = Enter, fire 2 = back.  Either port.
static void joy_menu_poll(void)
{
	static uint32_t prev, t_next;
	uint32_t in = INPUTS, j = (in & 0x3F) | ((in >> 8) & 0x3F);
	uint32_t now = millis(), pressed = j & ~prev;
	prev = j;
	if (learning || input_pads_held()) return;
	if (pressed & 0x08) input_menu_push(MK_UP);
	if (pressed & 0x04) input_menu_push(MK_DOWN);
	if (pressed & 0x02) input_menu_push(MK_LEFT);
	if (pressed & 0x01) input_menu_push(MK_RIGHT);
	if (pressed & 0x10) input_menu_push(MK_ENTER);
	if (pressed & 0x20) input_menu_push(MK_ESC);
	if (pressed & 0x0F) t_next = now + 400;
	else if ((j & 0x0C) && (int32_t)(now - t_next) >= 0) {
		input_menu_push((j & 0x08) ? MK_UP : MK_DOWN);
		t_next = now + 80;
	}
}

// the Keyboard page waits for a key: Esc gives up, Backspace leaves the job
// without one, any other key is the job's (and no other job's)
static void keys_poll(void)
{
	if (!klearn) return;
	int k = input_learnt_key();
	if (!k) return;
	klearn = 0;
	if (k != 0x076) {
		int i = kidx(menu_sel - KI_A0);
		if (k == 0x066 || k == 0x200) keys[i] = 0;
		else {
			for (int j = 0; j < KM_COUNT; j++) if (keys[j] == k) keys[j] = 0;
			keys[i] = k;
		}
		input_keymap(keys);
		cfg_save();
	}
	draw_menu();
}

// the Controls page waits for a pad button: it takes the job
static void learn_poll(void)
{
	if (!learning) return;
	int b = input_pad_learnt();
	if (b < 0) return;
	int j = ctrl_job[menu_sel - CI_JOB0];
	for (int i = 0; i < 8; i++) if (job[i] == j) job[i] = J_NONE;   // (one button a job)
	job[b] = j;
	learning = 0;
	core_write(); cfg_save();
	draw_menu();
}

// ------------------------------------------------------------ main
static __attribute__((noinline)) void pick_home_card(void)
{
	FILINFO fi;
	int has0 = card_ok[0] && f_stat("0:/a7800", &fi) == FR_OK;
	int has1 = card_ok[1] && f_stat("1:/a7800", &fi) == FR_OK;
	home_card = (!has0 && has1) || (!card_ok[0] && card_ok[1]);
	f_chdrive(home_card ? "1:" : "0:");
}

int main(void)
{
	POST = 0x01;
	printf_("\n" VERSION "\n");
	CORE_CFG = 0;
	set_video();
	osd_show(0);
	input_init();

	for (int tries = 0; tries < 3 && !card_ok[0]; tries++) {
		card_ok[0] = f_mount(&fs[0], "0:", 1) == FR_OK;
		if (!card_ok[0]) delay_ms(200);
	}
	card_ok[1] = f_mount(&fs[1], "1:", 1) == FR_OK;
	for (int v = 2; v < FF_VOLUMES; v++) {
		int c = VolToPart[v].pd;
		if (!card_ok[c] || fs[c].volbase == 0) continue;
		char dn[3] = { '0' + v, ':', 0 };
		card_ok[v] = f_mount(&fs[v], dn, 1) == FR_OK;
		if (card_ok[v] && fs[v].volbase == fs[c].volbase) { f_unmount(dn); card_ok[v] = 0; }
	}
	sd_mounted = card_ok[0] | card_ok[1];
	pick_home_card();
	POST = sd_mounted ? 0x02 : 0x42;
	memcpy(keys, keys_default, sizeof(keys));
	if (sd_mounted) { next_cfg_load(); cfg_load(); bios_load(); sk_load(); }
	input_keymap(keys);
	set_video();
	core_write();

	int ok = sd_mounted && autoload && game[0] && game_start(game);
	if (!ok) menu_open();

	input_pads(1);
	for (;;) {
		input_poll();
		hsc_poll(0);
		sk_poll(0);
		// (0.15) the pads given back to the game as soon as they are let go: 0.4
		// to 0.14 looked for a change of the hold, and missed one that came
		// and went between two looks (a button let go at once after closing
		// the menu), leaving the pads off until something else wrote the
		// settings (a mouse click)
		if ((osd_visible() || input_pads_held()) != joyoff_set) core_write();
		POST = 0x80 | ((millis() >> 9) & 0x3F);
		uint32_t mp;
		if (input_mouse_paddle(&mp)) { mouse_val = mp; core_write(); }
		if (input_mouse_packet(&mp)) CORE_CFG6 = mp;
		if (input_take_menu_toggle()) { if (osd_visible()) menu_close(); else menu_open(); }
		if (input_take_reset()) console_reset();
		if (osd_visible()) {
			joy_menu_poll();
			learn_poll();
			keys_poll();
			{   // (0.7) the Controls page's live pad line
				static uint32_t jr;
				if (menu_mode == M_CTRL && JOY_RAW != jr) { jr = JOY_RAW; draw_menu(); }
			}
			int k; while ((k = input_menu_key())) menu_key(k);
			static uint32_t scroll_next;
			if (scroll_on && osd_visible() && (int32_t)(millis() - scroll_next) >= 0) {
				scroll_next = millis() + 220;
				scroll_t++;
				draw_menu();
			}
		}
	}
}
