// NEXT7800 core: MiSTer's Atari7800 (Atari 7800 and 2600, by Kitrinx /
// Jamie Blanks; MIT) with the Next's I/O.  Atari7800.sv's emu module, made
// over for the Next:
//
//   - the cartridge's ROM (up to 2 MB), its RAM, the BIOS and the High
//     Score Cartridge's RAM are in the SRAM (MiSTer: SDRAM and block RAM),
//     read and written in one slot of the SRAM's sequencer in every clock,
//     at the address the console's bus has (below)
//   - MiSTer's ARM side (hps_io: the menu's settings, the file downloads,
//     the keyboard) is the control CPU, host_soc.v, and its firmware (fw/);
//     the firmware reads the .a78 header and sets what Atari7800.sv took
//     from it, and sends the cartridge's bytes past detect2600 (the 2600
//     bank switching scheme) as they go into the SRAM
//   - left out: the ARM cartridges (DPC+, CDF, BUS), the BupChip, composite
//     video, the custom palette, light gun, trakball, keypads, mice and
//     the SaveKey (rtl/top.sv, rtl/cart2600.sv: NEXT7800)
//   - the console's pads: Mega Drive pads (or Atari sticks) with each
//     button given a job by the menu (core_cfg2); paddles from the d-pad or
//     the mouse
//
// Clock: clk_sys is 14.2867 MHz (a 7800 game) or 14.3497 MHz (a 2600 game),
// clocks_a78.v; clk_mem, four times it and in phase with it, runs the SRAM.
//
// core_cfg (control CPU register 0x1C):
//   [0]     run (0 holds the console in reset and clears its RAM)
//   [1]     a 2600 game (the TIA's video; else a 7800 one)
//   [3:2]   region: 0 automatic, 1 NTSC, 2 PAL
//   [4]     boot through the BIOS (7800 games, a BIOS loaded)
//   [5]     High Score Cartridge
//   [6]     the cartridge's bytes are being loaded (detect2600 sees them)
//   [8:7]   palette: 0 warm, 1 cool, 2 hot
//   [9]     flicker blend (2600)
//   [10]    the TIA's two voices on the left and right (stereo)
//   [11]    Mega Drive pads (else Atari sticks)
//   [12]    player 1 on the right-hand port
//   [14:13] low-pass: 0 off, 1 light, 2 strong
//   [15]    mono
//   [16]    the pads held off (the menu is open)
//   [18:17] port 1 controller: 0 as the cartridge says, 1 joystick, 2 paddles
//   [20:19] port 2 controller
//   [22]    load the switches below (a rising edge)
//   [23]    left difficulty A (else B)  [24] right difficulty A  [25] 2600 black & white
//   [27:26] BIOS size: 0 4 KB, 1 16 KB, 2 32 KB
//   [17]    two POKEYs both in the middle (else POKEY 1 right, POKEY 2 left)
//   [28]    the High Score Cartridge's RAM is being saved: clear its flag
//   [29]    the SaveKey's is being saved: clear its flag
// core_cfg2 (0x2D): a job for each pad button, 4 bits each: B, C, Z, Y, X,
//   A, Start, Mode (bits 3:0 = B): 0 none, 1 fire 1, 2 fire 2, 3 pause
//   (7800) / colour - black & white (2600), 4 select, 5 reset, 6 left
//   difficulty, 7 right difficulty
// core_cfg3 (0x2E): the .a78 header: [15:0] cartridge flags (bytes 53-54),
//   [23:16] mapper (byte 64, v4), [24] XM, [25] PAL (byte 57),
//   [26] POKEY 1's IRQ, [27] POKEY 2's (the one at $440), [28] the YM2151's
// core_cfg4 (0x2F): [22:0] the ROM's size in bytes, [26:23] port 1's
//   controller (byte 55), [30:27] port 2's (byte 56)
// core_cfg5 (0x30): [7:0] the mouse's paddle position, [8] the mouse's
//   button (paddle 1's position follows the mouse when it changes),
//   [9] show the overscan, [10] clear the RAM with random values (else 0),
//   [12] port 1's paddles A and B swapped, [13] port 2's,
//   [19:14] the 2600 bank switching scheme (0: detect2600's),
//   [22:20] port 1's controller: 0 as the cartridge says, 1 joystick,
//   2 paddles, 3 light gun, 4 trakball, 5 SaveKey; [25:23] port 2's,
//   [27:26] the light gun's crosshair: 0 small, 1 medium, 2 big, 3 none,
//   [31:29] the light gun's aim (the hit 2 pixels further right a step),
//   [28] paused (the menu is open, with "pause with the menu" on)
// core_cfg6 (0x31): the mouse's packets as MiSTer's ps2_mouse: [24] toggles
//   with each, [23:16] Y, [15:8] X, [7:0] the buttons and signs
//
// core_status (0x1D): [0] the High Score Cartridge's RAM was written (the
//   firmware saves it), [1] left difficulty A, [2] right difficulty A,
//   [3] black & white, [4] the TIA's video is on, [5] PAL,
//   [13:8] the bank switching scheme detect2600 found, [14] the SaveKey
//   was written, [15] paused (F6 or the menu)
// core_status2 (0x1E): [9:0] the console's lines a frame, [10] clk_sys is
//   locked, [11] it is the 2600's (sel26)
//
// SRAM map (bytes; a 16-bit word holds an even byte in its low half):
//   0x000000  the cartridge's ROM, up to 2 MB
//   0x200000  the cartridge's RAM (SuperGame, XM, 2600 RAM carts), 256 KB
//   0x240000  the BIOS, up to 32 KB
//   0x248000  the High Score Cartridge's RAM, 2 KB
//   0x250000  the SaveKey's EEPROM, 32 KB
//
// MIT (Atari7800.sv) / GPL-3.0 (the Next's parts)

module a7800next_core
(
	input         clk_sys,       // 14.29 / 14.35 MHz
	input         clk_mem,       // four times it, in phase
	input         reset,

	// SRAM
	output reg [20:0] sram_a = 0,
	output reg [15:0] sram_dout = 0,
	(* dont_touch = "true" *)
	output reg [15:0] sram_dout_en = 0,   // (a copy for each pin: each goes in its I/O block)
	input  [15:0] sram_din,
	output        sram_ce_n,
	output reg    sram_oe_n = 1,
	output reg    sram_we_n = 1,
	output reg    sram_ub_n = 0,
	output reg    sram_lb_n = 0,

	// SD card
	output        sd_cs_n,
	output        sd_cs1_n,
	output        sd_sclk,
	output        sd_mosi,
	input         sd_miso,

	// PS/2
	input   [1:0] ps2_clk_in,
	input   [1:0] ps2_dat_in,
	output  [1:0] ps2_clk_low,
	output  [1:0] ps2_dat_low,

	// Next keyboard, joysticks, buttons
	output  [7:0] keyb_row_n,
	input   [6:0] keyb_col_n,
	input   [5:0] joy_pins,
	output        joy_sel,
	input   [2:0] buttons_n,
	output        uart_tx,

	// video (to video_a78, clk_sys)
	output  [5:0] vid_r, vid_g, vid_b,
	output        vid_ce,
	output        vid_hbl, vid_vbl,
	output        vid_hs, vid_vs,
	output        sel26,         // the console clock for a 2600 game (clocks_a78)
	output        vid_blank,     // paused: no picture (the console's video stands still)
	input         locked_sys,
	input   [9:0] vid_lines,
	output        io_osd,
	output        io_strobe,
	output [15:0] io_din,

	// audio
	output        audio_l,
	output        audio_r,
	output [15:0] pcm_l,
	output [15:0] pcm_r,
	output reg    pcm_ce = 0,

	output  [7:0] misc,
	output [15:0] video_cfg,
	output [31:0] pos_cfg      // the picture's position (0x32)
);

assign sram_ce_n = 1'b0;

// ------------------------------------------------------------------ control CPU
wire [55:0] keyb_matrix;
wire  [5:0] joy_l, joy_r, ext_l, ext_r;
wire [31:0] core_cfg, core_cfg2, core_cfg3, core_cfg4, core_cfg5, core_cfg6, core_cfg8;
wire        soc_uart_tx;
wire  [7:0] post_code;
wire        dl_req_t;
reg         dl_ack_t = 0;
wire        dl_rd;
wire [20:0] dl_addr;
wire [15:0] dl_data;
reg  [15:0] dl_q = 0;
wire [10:0] ps2_key;
wire [31:0] core_status, core_status2;

reg [2:0] btn_s1 = 0, btn_s2 = 0;
always @(posedge clk_sys) begin btn_s1 <= ~buttons_n; btn_s2 <= btn_s1; end

wire soc_sd_cs_n, soc_sd_card, soc_flash;
assign sd_cs_n  = soc_sd_cs_n |  soc_sd_card | soc_flash;
assign sd_cs1_n = soc_sd_cs_n | ~soc_sd_card | soc_flash;

localparam FW_WORDS = 14336;    // 56 KB, 14 block RAMs (fw_a.hex ... fw_n.hex; 0.9: was 13)
host_soc #(
	.RAM_WORDS(FW_WORDS),
	.MS_DIV   (14286),          // 14.2867 MHz: 14287 clocks a ms (0.4 % fast with a 2600 game)
	.UART_DIV (123),            // 124 clocks a bit: 115215 baud
	.STACK    (FW_WORDS * 4)
) soc (
	.clk          (clk_sys),
	.reset        (reset),
	.io_osd       (io_osd),
	.io_strobe    (io_strobe),
	.io_din       (io_din),
	.sd_cs_n      (soc_sd_cs_n),
	.sd_card      (soc_sd_card),
	.sd_flash     (soc_flash),
	.sd_sclk      (sd_sclk),
	.sd_mosi      (sd_mosi),
	.sd_miso      (sd_miso),
	.ps2_clk_in   (ps2_clk_in),
	.ps2_dat_in   (ps2_dat_in),
	.ps2_clk_low  (ps2_clk_low),
	.ps2_dat_low  (ps2_dat_low),
	.keyb_matrix  (keyb_matrix),
	.joy_l        (joy_l),
	.joy_r        (joy_r),
	.buttons      (btn_s2),
	.joy_raw      ({ext_r[5], ext_l[5], ext_r[4:0], joy_r, ext_l[4:0], joy_l}),
	.uart_tx      (soc_uart_tx),
	.i2c_in       (2'b11),
	.i2c_low      (),
	.post_code    (post_code),
	.trap         (),
	.misc         (misc),
	.video_cfg    (video_cfg),
	.core_cfg     (core_cfg),
	.core_status  (core_status),
	.core_status2 (core_status2),
	.core_status3 (32'd0),
	.dl_req_t     (dl_req_t),
	.dl_ack_t     (dl_ack_t),
	.dl_rd        (dl_rd),
	.dl_addr      (dl_addr),
	.dl_data      (dl_data),
	.dl_q         (dl_q),
	.dl_last      (),
	.core_cfg2    (core_cfg2),
	.core_cfg3    (core_cfg3),
	.core_cfg4    (core_cfg4),
	.core_cfg5    (core_cfg5),
	.core_cfg6    (core_cfg6),
	.core_cfg7    (pos_cfg),
	.core_cfg8    (core_cfg8),
	.key          (ps2_key),
	.blk_rd       (4'd0),
	.blk_wr       (4'd0),
	.blk_lba      (128'd0),
	.blk_ack      (),
	.blk_res      (),
	.buff_addr    (),
	.buff_dout    (),
	.buff_wr      (),
	.buff_din     (32'd0),
	.img_mounted  (),
	.img_size     (),
	.img_readonly ()
);

next_keyb keyb (.clk(clk_sys), .row_n(keyb_row_n), .col_n(keyb_col_n), .matrix(keyb_matrix));

reg  [31:0] cfg = 0, cfg2 = 0, cfg3 = 0, cfg4 = 0, cfg5 = 0, cfg6 = 0;
always @(posedge clk_sys) begin cfg <= core_cfg; cfg2 <= core_cfg2; cfg3 <= core_cfg3; cfg4 <= core_cfg4; cfg5 <= core_cfg5; cfg6 <= core_cfg6; end

wire md_en = cfg[11];
wire joy_p7;
next_joystick #(.SLOT(28573), .STEP(170), .MID(150)) joy   // 2 ms, 12 us at 14.29 MHz
(
	.clk  (clk_sys),
	.p1(joy_pins[0]), .p2(joy_pins[1]), .p3(joy_pins[2]), .p4(joy_pins[3]), .p6(joy_pins[4]), .p9(joy_pins[5]),
	.md_en(md_en),
	.sel  (joy_sel),
	.p7   (joy_p7),
	.joy_l(joy_l),
	.joy_r(joy_r),
	.ext_l(ext_l),
	.ext_r(ext_r)
);
// (pin 7 is the pads' select line with Mega Drive pads, else the debug UART)
assign uart_tx = md_en ? joy_p7 : soc_uart_tx;

// ------------------------------------------------------------------ settings
wire       run        = cfg[0];
wire       tia_mode   = cfg[1];
wire [1:0] region     = cfg[3:2];
wire       use_bios   = cfg[4] & ~cfg[1];
wire       hsc_en     = cfg[5];
wire       dl_on      = cfg[6];
wire [1:0] pal_temp   = cfg[8:7];
wire       flickblend = cfg[9];
wire       tia_stereo = cfg[10];
wire       joyswap    = cfg[12];
wire [1:0] lp_mode    = cfg[14:13];
wire       mono       = cfg[15];
wire       pads_off   = cfg[16];
wire [2:0] port_a_cfg = cfg5[22:20];
wire [2:0] port_b_cfg = cfg5[25:23];
wire       show_overscan = cfg5[9];
wire       clear_random  = cfg5[10];
wire       pd_swap_a  = cfg5[12];
wire       pd_swap_b  = cfg5[13];
wire [5:0] bank_force = cfg5[19:14];
wire [1:0] gun_size   = cfg5[27:26];
wire       menu_pause = cfg5[28];
wire [2:0] gun_tune   = cfg5[31:29];   // (0.17) the light gun's aim: the sensor 2 pixels later a step (MiSTer's Gun X Tuning)
wire [24:0] ps2_mouse = cfg6[24:0];
wire [1:0] bios_size  = cfg[27:26];
wire [15:0] cart_flags  = cfg3[15:0];
wire  [7:0] cart_mapper = cfg3[23:16];
wire        cart_xm     = cfg3[24];
wire        cart_pal    = cfg3[25];
wire [31:0] cart_size   = {9'd0, cfg4[22:0]};
wire  [3:0] joy0_type   = cfg4[26:23];
wire  [3:0] joy1_type   = cfg4[30:27];

assign sel26 = tia_mode;

reg  [3:0] run_s = 0;
always @(posedge clk_sys) run_s <= {run_s[2:0], run & ~reset};
wire       core_reset = ~run_s[3];

// ------------------------------------------------------------------ pads
// A port's buttons, a bit each: {Mode, Start, A, X, Y, Z, C, B}
function [7:0] pad_btn(input [5:0] j, input [5:0] e);
	pad_btn = {e[5], e[4], e[3], e[2], e[1], e[0], j[5], j[4]};
endfunction
// the jobs the buttons are given (core_cfg2): MiSTer's joystick bits
//   [0] right [1] left [2] down [3] up [4] fire 1 [5] fire 2 [6] pause /
//   B&W [7] select [8] reset [10] left difficulty [11] right difficulty
function [11:0] pad_joy(input [5:0] j, input [5:0] e, input [31:0] map);
	integer b;
	reg [7:0] p;
	begin
		p = pad_btn(j, e);
		pad_joy = {8'd0, j[3:0]};
		for (b = 0; b < 8; b = b + 1)
			if (p[b])
				case (map[b * 4 +: 4])
					4'd1: pad_joy[4]  = 1'b1;
					4'd2: pad_joy[5]  = 1'b1;
					4'd3: pad_joy[6]  = 1'b1;
					4'd4: pad_joy[7]  = 1'b1;
					4'd5: pad_joy[8]  = 1'b1;
					4'd6: pad_joy[10] = 1'b1;
					4'd7: pad_joy[11] = 1'b1;
					default: ;
				endcase
	end
endfunction

// the keyboard: the controls are the firmware's (0.9: each key chosen on the
// menu's Keyboard page, for both players and the console's switches):
// core_cfg8 [11:0] player 1's joystick bits, [23:12] player 2's.  F6 (pause
// the game) stays here.
reg  k_halt = 0;
reg  key_t = 0;
always @(posedge clk_sys) begin
	key_t <= ps2_key[10];
	if (key_t != ps2_key[10] && ps2_key[8:0] == 9'h00B) k_halt <= ps2_key[9];
	if (core_reset && !run) k_halt <= 0;
end
reg  [23:0] cfg8 = 0;
always @(posedge clk_sys) cfg8 <= core_cfg8[23:0];
wire [11:0] kjoy  = cfg8[11:0];
wire [11:0] kjoy2 = cfg8[23:12];

// (Start + Z opens the menu: that pad is then held off until all its
// buttons and directions are up, so the game doesn't see the chord.  And
// Start itself waits: held 0.1 s without Z it goes through, let go sooner it
// goes through for 0.1 s then (a tap still works), and with Z pressed in
// that time never: so Start before Z doesn't reset the game.)
wire [7:0] pb_l0 = pad_btn(joy_l, md_en ? ext_l : 6'd0);
wire [7:0] pb_r0 = pad_btn(joy_r, md_en ? ext_r : 6'd0);
wire       st_l, st_r;
start_gate sg_l (.clk(clk_sys), .start(pb_l0[6]), .z(pb_l0[2]), .out(st_l));
start_gate sg_r (.clk(clk_sys), .start(pb_r0[6]), .z(pb_r0[2]), .out(st_r));
wire [7:0] pb_l = {pb_l0[7], pb_l0[6], pb_l0[5:0]};
wire [7:0] pb_r = {pb_r0[7], pb_r0[6], pb_r0[5:0]};
reg  chord_l = 0, chord_r = 0;
always @(posedge clk_sys) begin
	if (pb_l[6] & pb_l[2]) chord_l <= 1; else if (~|pb_l && ~|joy_l[3:0]) chord_l <= 0;
	if (pb_r[6] & pb_r[2]) chord_r <= 1; else if (~|pb_r && ~|joy_r[3:0]) chord_r <= 0;
end
// (the pad's ext bits with Start as start_gate lets it through: e[4])
wire  [5:0] ext_lg = md_en ? {ext_l[5], st_l, ext_l[3:0]} : 6'd0;
wire  [5:0] ext_rg = md_en ? {ext_r[5], st_r, ext_r[3:0]} : 6'd0;
wire [11:0] pj_l = (chord_l | (pb_l[6] & pb_l[2])) ? 12'd0 : pad_joy(joy_l, ext_lg, cfg2);
wire [11:0] pj_r = (chord_r | (pb_r[6] & pb_r[2])) ? 12'd0 : pad_joy(joy_r, ext_rg, cfg2);
wire [11:0] joy0 = pads_off ? 12'd0 : (joyswap ? pj_r : pj_l) | kjoy;   // player 1
wire [11:0] joy1 = pads_off ? 12'd0 : (joyswap ? pj_l : pj_r) | kjoy2;  // player 2

// the switches that stay where they are put: the difficulties and the
// 2600's colour / black & white, flipped by a press, set by the menu
reg  ldiff_a = 0, rdiff_a = 0, bw = 0, sw_load_d = 0;
reg  ldiff_d = 0, rdiff_d = 0, bw_d = 0;
wire is_ldiff = joy0[10] | joy1[10];
wire is_rdiff = joy0[11] | joy1[11];
wire is_bw    = (joy0[6] | joy1[6]) & tia_mode;
always @(posedge clk_sys) begin
	sw_load_d <= cfg[22];
	ldiff_d <= is_ldiff; rdiff_d <= is_rdiff; bw_d <= is_bw;
	if (cfg[22] & ~sw_load_d) begin ldiff_a <= cfg[23]; rdiff_a <= cfg[24]; bw <= cfg[25]; end
	else begin
		if (is_ldiff & ~ldiff_d) ldiff_a <= ~ldiff_a;
		if (is_rdiff & ~rdiff_d) rdiff_a <= ~rdiff_a;
		if (is_bw & ~bw_d)       bw      <= ~bw;
	end
end

// paused: F6 flips it (MiSTer's halt), or the menu while it is open
reg  halt = 0, k_halt_d = 0;
always @(posedge clk_sys) begin
	k_halt_d <= k_halt;
	if (core_reset) halt <= 0;
	else if (k_halt & ~k_halt_d) halt <= ~halt;
end
wire paused = (halt | menu_pause) & ~core_reset;
assign vid_blank = paused;

// paddles: each player's d-pad (left / right) turns a paddle; the mouse
// turns player 1's when it moves.  Positions 0-255, 128 the middle; right
// is lower (less resistance: the TIA's capacitor charges sooner)
reg  [7:0] pd0 = 8'd128, pd1 = 8'd128;
reg [14:0] pd_div = 0;
reg  [7:0] mouse_d = 0;
always @(posedge clk_sys) begin
	pd_div <= (pd_div == 15'd19999) ? 15'd0 : pd_div + 1'd1;   // 1.4 ms: a sweep in 0.36 s
	if (pd_div == 0) begin
		if (joy0[1] && pd0 != 8'd255) pd0 <= pd0 + 1'd1;
		if (joy0[0] && pd0 != 8'd0)   pd0 <= pd0 - 1'd1;
		if (joy1[1] && pd1 != 8'd255) pd1 <= pd1 + 1'd1;
		if (joy1[0] && pd1 != 8'd0)   pd1 <= pd1 - 1'd1;
	end
	mouse_d <= cfg5[7:0];
	if (mouse_d != cfg5[7:0]) pd0 <= cfg5[7:0];
end
wire pdb0 = joy0[4] | cfg5[8];
wire pdb1 = joy1[4];

// the ports' controllers (Atari7800.sv's types): 0 none, 1 joystick,
// 2 light gun, 3 paddles, 4 trakball, 11 SaveKey.  The .a78 header's: 0 none,
// 1 7800 joystick, 2 light gun, 3 paddles, 4 trakball, 5 2600 joystick,
// 10 SaveKey / AtariVox; the rest (driving, keypads, mice) as a joystick.
function [3:0] port_type(input [2:0] c, input [3:0] hdr);
	case (c)
		3'd1: port_type = 4'd1;
		3'd2: port_type = 4'd3;
		3'd3: port_type = 4'd2;
		3'd4: port_type = 4'd4;
		3'd5: port_type = 4'd11;
		default: port_type = hdr == 4'd0 ? 4'd0 : hdr == 4'd2 ? 4'd2 : hdr == 4'd3 ? 4'd3 :
		                     hdr == 4'd4 ? 4'd4 : hdr == 4'd10 ? 4'd11 : 4'd1;
	endcase
endfunction
wire [3:0] porta_type = port_type(port_a_cfg, tia_mode ? 4'd1 : joy0_type);
wire [3:0] portb_type = port_type(port_b_cfg, tia_mode ? 4'd1 : joy1_type);

// ------------------------------------------------------------------ the console
wire  [7:0] PAin_w, PBin, PAout, PBout;
reg   [7:0] PAin;
reg   [3:0] idump;
reg   [1:0] ilatch;
wire  [3:0] iout;
wire        tia_en, tia_pal, tia_f1;
wire  [7:0] R, G, B;
wire        HSync, VSync, HBlank, VBlank, VBlank_orig, ce_pix_raw;
wire [15:0] AUDIO_L, AUDIO_R;
wire [15:0] bios_addr;
wire  [7:0] din;
wire        RW;
wire  [7:0] cart_din;
wire        cart_read;
wire [24:0] cart_addr;
wire [17:0] cartram_addr;
wire        cartram_wr, cartram_rd;
wire  [7:0] cartram_wrdata;
wire        hsc_ram_cs;
wire        bios_sel;
wire        PAread;
wire  [3:0] i_read;
wire  [7:0] qa;                         // the SRAM's byte for the bus (below)
wire  [7:0] qram;                       // the cartridge RAM's last byte read (below)
wire  [5:0] force_bs;
wire  [2:0] mapper_revision;
wire        sc;

wire region_select = region == 2'd0 ? (tia_en ? tia_pal : cart_pal) : region[1];

// a little noise for the 2600 mappers that want it
reg [15:0] lfsr = 16'hACE1;
always @(posedge clk_sys) lfsr <= {lfsr[14:0], lfsr[15] ^ lfsr[13] ^ lfsr[12] ^ lfsr[10]};

Atari7800 main
(
	.clk_sys      (clk_sys),
	.reset        (core_reset),
	.loading      (~run),
	.pause        (paused),

	.RED          (R),
	.GREEN        (G),
	.BLUE         (B),
	.HSync        (HSync),
	.VSync        (VSync),
	.HBlank       (HBlank),
	.VBlank       (VBlank),
	.VBlank_orig  (VBlank_orig),
	.ce_pix       (ce_pix_raw),
	.comp         (),
	.comp_tog     (),
	.comp_maria   (),
	.show_border  (1'b0),          // (0.13: the 320-pixel picture only: with MARIA's border the line was 372 pixels and the video scaler, made for 320, cut the right side off)
	.show_overscan(show_overscan),
	.PAL          (region_select),
	.pal_temp     (pal_temp),
	.tia_mode     (tia_mode),
	.bypass_bios  (~use_bios),
	.cart_present (1'b1),
	.pokey_irq    (cfg3[26]),     // (the firmware: the a78 v4 header's interrupts, or the Sound page)
	.pokey2_irq   (cfg3[27]),
	.ym_irq       (cfg3[28]),
	.pokey_mix    (cfg[17]),
	.minnie_en    (1'b0),
	.minnie_alt   (1'b0),
	.hsc_en       (hsc_en),
	.hsc_ram_dout (qa),
	.hsc_ram_cs   (hsc_ram_cs),

	.AUDIO_R      (AUDIO_R),
	.AUDIO_L      (AUDIO_L),

	.cart_out     (qa),
	.cart_read    (cart_read),
	.cart_size    (cart_size),
	.cart_addr_out(cart_addr),
	.cart_flags   (tia_mode ? 16'd0 : cart_flags),
	.cart_mapper  (tia_mode ? 8'd0 : cart_mapper),
	.cart_save    (8'd0),
	.cart_din     (cart_din),
	.cart_xm      (tia_mode ? 8'd0 : {7'd0, cart_xm}),
	.ps2_key      (ps2_key),      // (the XEGS keyboard, through POKEY)

	.cartram_addr   (cartram_addr),
	.cartram_wr     (cartram_wr),
	.cartram_rd     (cartram_rd),
	.cartram_wrdata (cartram_wrdata),
	.cartram_data   (qram),       // (0.18: held from the last RAM read, below)
	.clk_arm        (1'b0),
	.mapper_load_start(1'b0),
	.mapper_load_addr (25'd0),
	.mapper_load_valid(1'b0),
	.mapper_load_data (8'd0),
	.mapper_load_end  (1'b0),
	.mapper_load_wait (),
	.mapper_init_busy (),
	.arm_reset        (1'b1),
	.ddram_clk        (),
	.ddram_addr       (),
	.ddram_burstcnt   (),
	.ddram_busy       (1'b0),
	.ddram_dout       (64'd0),
	.ddram_dout_ready (1'b0),
	.ddram_rd         (),
	.ddram_din        (),
	.ddram_be         (),
	.ddram_we         (),
	.fa2_nvram_request(),
	.fa2_nvram_write  (),
	.fa2_nvram_addr   (),
	.fa2_nvram_wdata  (),
	.fa2_nvram_rdata  (8'hFF),
	.fa2_nvram_ready  (1'b1),
	.fa2_nvram_dirty  (),

	.bios_out     (qa),
	.AB           (bios_addr),
	.RW           (RW),
	.dout         (din),

	.idump        (idump),
	.ilatch       (ilatch),
	.i_out        (iout),
	.tia_en       (tia_en),
	.tia_hsync    (),
	.use_stereo   (tia_stereo),
	.cpu_driver   (1'b1),
	.tia_f1       (tia_f1),
	.tia_pal      (tia_pal),
	.tia_stab     (1'b0),           // (0: the TIA's "smart" stabilised video)

	.PAin         (PAin),
	.PBin         (PBin),
	.PAout        (PAout),
	.PBout        (PBout),
	.PAread       (PAread),

	.force_bs     (tia_mode ? (|bank_force ? bank_force : force_bs) : 6'd0),
	.mapper_revision(mapper_revision),
	.cdf_ldx      (1'b0),
	.cdf_ldy      (1'b0),
	.cdf_fetch_offset_enable(1'b0),
	.cdf_fetch_offset(8'd0),
	.cdfj_entry   (32'd0),
	.cdfj_stack   (32'd0),
	.arm_audio_size_addr(16'd0),
	.sc           (sc),
	.clearval     (clear_random ? lfsr[7:0] : 8'h00),
	.random       (lfsr[7:0]),
	.decomb       (1'b0),
	.mapper       (6'd0),
	.tape_in      (2'b00),
	.fix_sc_cs    (1'b0),

	.pal_load     (1'b0),
	.pal_addr     (10'd0),
	.pal_wr       (1'b0),
	.pal_data     (8'd0),
	.blend        (flickblend),
	.i_read       (i_read),
	.bios_sel_o   (bios_sel)
);

// ------------------------------------------------------------------ the RIOT's and TIA's inputs (Atari7800.sv)
// 2600: PB 0, 1, 3, 6, 7 reset, select, B&W, left and right difficulty;
// 7800: the same, with pause in place of B&W.  PB 2 and 4 are outputs that
// set two-button mode.
assign PBin[7] = ~rdiff_a;
assign PBin[6] = ~ldiff_a;
assign PBin[5] = PBout[5];
assign PBin[4] = PBout[4];
assign PBin[3] = tia_en ? ~bw : ~(joy0[6] | joy1[6]);
assign PBin[2] = PBout[2];
assign PBin[1] = ~(joy0[7] | joy1[7]);
assign PBin[0] = ~(joy0[8] | joy1[8]);

// paddles: the TIA's dump pins (Atari7800.sv's paddle_timer)
wire [3:0] pad_wire;
wire [3:0] paddle_mask = {portb_type == 4'd3 ? 2'b11 : 2'b00, porta_type == 4'd3 ? 2'b11 : 2'b00};
// (a port's paddles A and B swapped: player 1 turns B, player 2 A; for
// Astroblast and Demons to Diamonds, which use 1B, and Tac Scan, 2B)
wire [7:0] pd_a0 = pd_swap_a ? pd1 : pd0, pd_a1 = pd_swap_a ? pd0 : pd1;
wire [7:0] pd_b0 = pd_swap_b ? pd1 : pd0, pd_b1 = pd_swap_b ? pd0 : pd1;
wire       pb_a0 = pd_swap_a ? pdb1 : pdb0, pb_a1 = pd_swap_a ? pdb0 : pdb1;
wire       pb_b0 = pd_swap_b ? pdb1 : pdb0, pb_b1 = pd_swap_b ? pdb0 : pdb1;
paddle_timer pt0 (clk_sys, 1'b1, core_reset || ~paddle_mask[0], {2'b0, pd_a0}, ~iout[1], i_read[0], pad_wire[0], );
paddle_timer pt1 (clk_sys, 1'b1, core_reset || ~paddle_mask[1], {2'b0, pd_a1}, ~iout[1], i_read[1], pad_wire[1], );
paddle_timer pt2 (clk_sys, 1'b1, core_reset || ~paddle_mask[2], {2'b0, pd_b0}, ~iout[1], i_read[2], pad_wire[2], );
paddle_timer pt3 (clk_sys, 1'b1, core_reset || ~paddle_mask[3], {2'b0, pd_b1}, ~iout[1], i_read[3], pad_wire[3], );
wire [3:0] pad_muxa = {~pb_a0, ~pb_a1, pad_wire[1:0]};
wire [3:0] pad_muxb = {~pb_b0, ~pb_b1, pad_wire[3:2]};

// the light gun: the mouse aims it (MiSTer's lightgun.sv), its left button
// is the trigger; the crosshair is drawn on the picture
wire gun_port = portb_type == 4'd2;
wire gun_en   = porta_type == 4'd2 || portb_type == 4'd2;
wire gun_target, gun_sensor, gun_trigger;
reg  ce_pix_old = 0;
always @(posedge clk_sys) ce_pix_old <= ce_pix_raw;
lightgun lightgun
(
	.CLK         (clk_sys),
	.RESET       (core_reset),
	.MOUSE       (ps2_mouse),
	.MOUSE_XY    (1'b1),
	.LIGHT       (|R[7:4] || |G[7:4] || |B[7:4]),
	.H_WIDTH     (tia_en ? 10'd160 : 10'd372),
	.JOY_X       (8'd0),
	.JOY_Y       (8'd0),
	.JOY_TRIG    (1'b0),
	.HDE         (~HBlank),
	.VDE         (~VBlank_orig),
	.CE_PIX      (ce_pix_raw & ~ce_pix_old),
	.BTN_MODE    (1'b1),
	.SIZE        (gun_size),
	.SENSOR_DELAY((tia_en ? 8'd20 : 8'd48) + {4'd0, gun_tune, 1'b0}),
	.LINE_DELAY  (tia_en ? 8'd1 : 8'd20),
	.TARGET      (gun_target),
	.SENSOR      (gun_sensor),
	.TRIGGER     (gun_trigger)
);

// the trakball (CX22 / CX80): the mouse's movement fed out a step for each
// read of the RIOT's port A (Atari7800.sv's)
reg  [7:0] mouse_x = 0, mouse_y = 0;
reg        dir_x = 0, dir_y = 0, xtog = 0, ytog = 0, tb_btn = 0, ms_old = 0;
reg  [3:0] trackball = 0;
always @(posedge clk_sys) begin
	ms_old <= ps2_mouse[24];
	if (PAread) begin
		if (mouse_y > 0) begin ytog <= ~ytog; mouse_y <= mouse_y - 1'd1; end
		if (mouse_x > 0) begin xtog <= ~xtog; mouse_x <= mouse_x - 1'd1; end
		trackball <= {ytog, dir_y, xtog, dir_x};
	end
	if (ms_old != ps2_mouse[24]) begin
		tb_btn  <= ps2_mouse[0] | ps2_mouse[1];
		mouse_x <= ps2_mouse[4] ? ~ps2_mouse[15:8] : ps2_mouse[15:8];
		mouse_y <= ps2_mouse[5] ? ~ps2_mouse[23:16] : ps2_mouse[23:16];
		dir_x   <= ~ps2_mouse[4];
		dir_y   <= ps2_mouse[5];
	end
end

// the SaveKey (a 24LC256 EEPROM on the port's pins 3 and 4: MiSTer's
// EEPROM_24LC0X), its 32 KB in the SRAM through slot B (below)
wire        sk_en = porta_type == 4'd11 || portb_type == 4'd11;
wire        ep_do;
wire  [7:0] sk_d;
wire [14:0] sk_a;
wire        sk_rd, sk_wr;
reg         sk_done = 0;
reg   [7:0] sk_q = 0;
EEPROM_24LC0X #(.ADDR_WIDTH(15), .PAGE_WIDTH(6)) savekey
(
	.clk          (clk_sys),
	.ce           (1'b1),
	.reset        (core_reset || ~sk_en),
	.SCL          (portb_type == 4'd11 ? PAout[3] : PAout[7]),
	.SDA_in       (portb_type == 4'd11 ? PAout[2] : PAout[6]),
	.SDA_out      (ep_do),
	.E_id         (3'd0),
	.WC_n         (1'b0),
	.data_from_ram(sk_q),
	.data_to_ram  (sk_d),
	.ram_addr     (sk_a),
	.ram_read     (sk_rd),
	.ram_write    (sk_wr),
	.ram_done     (sk_done)
);

wire joya_b2 = ~PBout[2] && ~tia_en;
wire joyb_b2 = ~PBout[4] && ~tia_en;
always @* begin
	// P2 F1, P2 F2, P1 F1, P1 F2
	idump = tia_en ? {(|portb_type ? 1'b0 : ~joy1[5]), 1'd0, (|porta_type ? 1'b0 : ~joy0[5]), 1'd0}
	               : {joy1[4], joy1[5], joy0[4], joy0[5]};
	PAin[7:4] = {~joy0[0], ~joy0[1], ~joy0[2], ~joy0[3]};      // P1: R L D U
	PAin[3:0] = {~joy1[0], ~joy1[1], ~joy1[2], ~joy1[3]};      // P2
	ilatch[0] = tia_en ? ~joy0[4] : ~(joy0[4] || joy0[5]);
	ilatch[1] = tia_en ? ~joy1[4] : ~(joy1[4] || joy1[5]);
	case (porta_type)
		4'd0: begin PAin[7:4] = 4'b1111; ilatch[0] = 1'b1; idump[1:0] = 2'b00; end
		4'd2: if (~gun_port) begin PAin[7:4] = {3'b111, gun_trigger}; ilatch[0] = ~gun_sensor; idump[1:0] = 2'b00; end
		4'd3: begin PAin[7:4] = {pad_muxa[3:2], 2'b11}; idump[1:0] = pad_muxa[1:0]; ilatch[0] = 1'b1; end
		4'd4: begin PAin[7:4] = trackball; ilatch[0] = ~tb_btn; idump[1:0] = 2'b00; end
		4'd11: begin PAin[6] = ep_do; end
		default: ;
	endcase
	case (portb_type)
		4'd0: begin PAin[3:0] = 4'b1111; ilatch[1] = 1'b1; idump[3:2] = 2'b00; end
		4'd2: if (gun_port) begin PAin[3:0] = {3'b111, gun_trigger}; ilatch[1] = ~gun_sensor; idump[3:2] = 2'b00; end
		4'd3: begin PAin[3:0] = {pad_muxb[3:2], 2'b11}; idump[3:2] = pad_muxb[1:0]; ilatch[1] = 1'b1; end
		4'd4: if (porta_type != 4'd4) begin PAin[3:0] = trackball; ilatch[1] = ~tb_btn; idump[3:2] = 2'b00; end
		4'd11: begin PAin[2] = ep_do; end
		default: ;
	endcase
	// two-button mode: pin 6 stays up
	if (joya_b2) ilatch[0] = 1'b1;
	if (joyb_b2) ilatch[1] = 1'b1;
end

// ------------------------------------------------------------------ the 2600's bank switching (detect2600)
// The firmware writes the cartridge's bytes into the SRAM a word at a time
// (the host port, below) with core_cfg's load bit up; each word is shown
// to detect2600 as its two bytes, as MiSTer's download would.
reg        dl_d = 0;
reg        det_v = 0;
reg [24:0] det_a = 0;
reg  [7:0] det_d = 0;
reg        det_hi = 0;
reg  [7:0] det_hb = 0;
reg        host_wr_p = 0;               // a host write went to the SRAM (from below)
reg [20:0] host_wr_a = 0;
reg [15:0] host_wr_d = 0;
always @(posedge clk_sys) begin
	dl_d  <= dl_on;
	det_v <= 0;
	if (det_hi) begin det_v <= 1; det_a <= det_a + 1'd1; det_d <= det_hb; det_hi <= 0; end
	else if (host_wr_p && dl_on && host_wr_a < 21'h100000) begin
		det_v <= 1; det_a <= {3'd0, host_wr_a, 1'b0}; det_d <= host_wr_d[7:0];
		det_hb <= host_wr_d[15:8]; det_hi <= 1;
	end
end

detect2600 detect2600
(
	.clk        (clk_sys),
	.load_start (dl_on & ~dl_d),
	.load_addr  (det_a),
	.load_valid (det_v),
	.load_end   (dl_d & ~dl_on),
	.cart_size  (cart_size),
	.data       (det_d),
	.force_bs   (force_bs),
	.sc         (sc),
	.mapper_revision(mapper_revision),
	.cdf_ldx    (),
	.cdf_ldy    (),
	.cdf_fetch_offset_enable(),
	.cdf_fetch_offset(),
	.cdfj_entry (),
	.cdfj_stack (),
	.arm_audio_size_addr()
);

// ------------------------------------------------------------------ sound
// MiSTer's samples are unsigned, silence at 0: halved, they are signed
wire [15:0] m_l = {1'b0, AUDIO_L[15:1]};
wire [15:0] m_r = {1'b0, AUDIO_R[15:1]};
wire [16:0] m_sum = {1'b0, m_l} + {1'b0, m_r};
reg signed [15:0] s_l = 0, s_r = 0;
always @(posedge clk_sys) begin
	s_l <= mono ? m_sum[16:1] : m_l;
	s_r <= mono ? m_sum[16:1] : m_r;
end
lowpass_a78 lp_l (.clk(clk_sys), .mode(lp_mode), .x(s_l), .y(pcm_l));
lowpass_a78 lp_r (.clk(clk_sys), .mode(lp_mode), .x(s_r), .y(pcm_r));
sigma_delta2 dac_l (.clk(clk_sys), .din(pcm_l), .dout(audio_l));
sigma_delta2 dac_r (.clk(clk_sys), .din(pcm_r), .dout(audio_r));

// a sample for HDMI about every 48 kHz (video_a78 resamples it)
reg [8:0] snd_div = 0;
always @(posedge clk_sys) begin
	pcm_ce  <= snd_div == 9'd297;
	snd_div <= (snd_div == 9'd297) ? 9'd0 : snd_div + 1'd1;
end

// ------------------------------------------------------------------ video out
// 6 bits a channel; a 2600's pixels (a TIA colour clock, four clk_sys
// clocks) are each sent twice, two clocks apart, so every line is 320
reg  [1:0] ce_d = 0;
always @(posedge clk_sys) ce_d <= {ce_d[0], ce_pix_raw};
assign vid_ce  = ce_pix_raw | (tia_en & ce_d[1]);
wire   gun_x   = gun_en & gun_target;
assign vid_r   = gun_x ? 6'h3F : R[7:2];
assign vid_g   = gun_x ? 6'h00 : G[7:2];
assign vid_b   = gun_x ? 6'h00 : B[7:2];
assign vid_hbl = HBlank;
assign vid_vbl = VBlank;
assign vid_hs  = HSync;
assign vid_vs  = VSync;

// ------------------------------------------------------------------ the High Score Cartridge's RAM written
reg hsc_dirty = 0;
always @(posedge clk_sys) begin
	if (cfg[6] | cfg[28]) hsc_dirty <= 0;                               // (a new game, or the firmware has it)
	else if (~RW & hsc_ram_cs & hsc_en & ~core_reset) hsc_dirty <= 1;
end

reg sk_dirty = 0;
assign core_status  = {16'd0, paused, sk_dirty, 2'd0, force_bs, 2'd0, region_select, tia_en, bw, rdiff_a, ldiff_a, hsc_dirty};
assign core_status2 = {20'd0, sel26, locked_sys, vid_lines};

// ------------------------------------------------------------------ SRAM
// Two accesses in every clk_sys clock, sequenced by clk_mem (four steps a
// clock, E0-E3, E0 on clk_sys's edge):
//   slot A, E2 to the next E0: the console's bus: the BIOS, the High Score
//     Cartridge's RAM, the cartridge's RAM or its ROM, whichever the bus's
//     address is for, read (or written) at that address.  The address is
//     the console's, as it stands in this clock (the cartridge's mapper and
//     the bus's own logic: half a clk_sys clock to settle, a multicycle
//     path in the XDC); the byte is in qa two clk_sys edges on, as the
//     console wants it (MiSTer's SDRAM gives it in about as long).
//   slot B, E0 to E2: the control CPU's host port (loading the game and
//     the BIOS, the High Score Cartridge's saves): the word is in dl_q two
//     clk_sys edges on.
// Each access has its address for two steps (35 ns); a write's WE is low
// from the middle of the first step to the middle of the second; OE (a
// read) goes low half a step after the address, and the data is taken at
// the end of the second step, by registers in the I/O blocks.
localparam [20:0] W_RAM  = 21'h100000;   // word address of 0x200000
localparam [20:0] W_BIOS = 21'h120000;   //                 0x240000
localparam [20:0] W_HSC  = 21'h124000;   //                 0x248000
localparam [20:0] W_SK   = 21'h128000;   //                 0x250000

// ---- slot A's request (combinational, clk_sys)
wire [14:0] bios_mask = bios_size == 2'd0 ? 15'h0FFF : bios_size == 2'd1 ? 15'h3FFF : 15'h7FFF;
wire [14:0] bios_off  = bios_addr[14:0] & bios_mask;
reg  [21:0] a_byte;
reg         a_wr, a_isram;
reg   [7:0] a_wd;
always @* begin
	a_wr = 1'b0;
	a_isram = 1'b0;
	a_wd = cartram_wrdata;
	if (bios_sel && use_bios)
		a_byte = {W_BIOS, 1'b0} + {7'd0, bios_off};
	else if (hsc_ram_cs) begin
		a_byte = {W_HSC, 1'b0} + {11'd0, bios_addr[10:0]};
		a_wr   = ~RW;
		a_wd   = din;
	end
	else if (cartram_rd | cartram_wr) begin
		a_byte = {W_RAM, 1'b0} + {4'd0, cartram_addr};
		a_wr   = cartram_wr;
		a_isram = 1'b1;
	end
	else
		a_byte = {1'b0, cart_addr[20:0]};
	if (core_reset) a_wr = 1'b0;
end

// ---- slot B's request (clk_sys): the host port, or the SaveKey
reg         host_pend = 0;
reg         dl_req_d = 0;
reg         host_rd = 0;
reg         b_go = 0, b_we = 0, b_sk = 0, sk_hi = 0, sk_busy = 0;
reg  [20:0] b_addr = 0;
reg  [15:0] b_data = 0;
reg   [1:0] b_be = 2'b11;
reg   [1:0] b_wait = 0;                  // clocks until a read's word is in b_q
wire [15:0] b_q;
always @(posedge clk_sys) begin
	dl_req_d  <= dl_req_t;
	host_wr_p <= 0;
	b_go    <= 0;
	sk_done <= 0;
	if (dl_req_t != dl_req_d) begin host_pend <= 1; host_rd <= dl_rd; end
	if (cfg[29]) sk_dirty <= 0;
	if (b_wait == 0 && host_pend) begin
		host_pend <= 0;
		b_go   <= 1;
		b_sk   <= 0;
		b_we   <= ~host_rd;
		b_addr <= dl_addr;
		b_data <= dl_data;
		b_be   <= 2'b11;
		if (host_rd) b_wait <= 2'd3;
		else begin
			dl_ack_t  <= ~dl_ack_t;      // (a write: done as far as the CPU need know)
			host_wr_p <= 1; host_wr_a <= dl_addr; host_wr_d <= dl_data;
		end
	end
	else if (b_wait == 0 && (sk_rd | sk_wr) && !sk_busy && !sk_done) begin
		// (one access for each of the EEPROM's requests: it lets go when done)
		b_go    <= 1;
		b_sk    <= 1;
		b_we    <= sk_wr;
		b_addr  <= W_SK + {7'd0, sk_a[14:1]};
		b_data  <= {sk_d, sk_d};
		b_be    <= sk_a[0] ? 2'b10 : 2'b01;
		sk_hi   <= sk_a[0];
		sk_busy <= 1;
		b_wait  <= 2'd3;
		if (sk_wr) sk_dirty <= 1;
	end
	if (b_wait != 0) begin
		b_wait <= b_wait - 1'd1;
		if (b_wait == 2'd1) begin
			if (b_sk) begin sk_q <= sk_hi ? b_q[15:8] : b_q[7:0]; sk_done <= 1; sk_busy <= 0; end
			else begin dl_q <= b_q; dl_ack_t <= ~dl_ack_t; end
		end
	end
end

// ---- the sequencer (clk_mem)
reg        tog = 0;
always @(posedge clk_sys) tog <= ~tog;

reg        tog_m = 0, tog_md = 0;
reg  [1:0] ph = 0;
always @(posedge clk_mem) begin
	tog_m  <= tog;
	tog_md <= tog_m;
	ph     <= (tog_m != tog_md) ? 2'd2 : ph + 1'd1;
end
wire [1:0] e = ph + 1'd1;                 // the step this edge begins (0: clk_sys's edge)

reg        a_hi = 0, a_hi_q = 0, a_we = 0;
// (0.18) the cartridge RAM's read strobe (top.sv: cartram_rd78 & mclk1) is
// up every other clk_sys clock only, and slot A reads the ROM in between, so
// qa changed back to a ROM byte before the CPU or MARIA took the RAM's: a
// game's own RAM read wrong (Cold Copy's graphics, built in its RAM at
// $4000, never showed).  The RAM's byte is now held in ram_m from a RAM
// read until the next one, as MiSTer's memory controller holds it.
reg        a_ram = 0;
reg  [7:0] ram_m = 0;
reg        sb_we = 0, sb_rd = 0, sa_rd = 0;
(* IOB = "TRUE" *) reg [15:0] din_r = 0;
reg [15:0] a_qm = 0, b_qm = 0;
always @(posedge clk_mem) begin
	din_r <= sram_din;
	case (e)
		2'd0: begin
			// slot A's read: the pins as taken now are in din_r at E1
			// slot B starts
			sram_a    <= b_addr;
			sb_we     <= b_go & b_we;
			sb_rd     <= ~(b_go & b_we);
			sram_ub_n <= (b_go & b_we) & ~b_be[1];
			sram_lb_n <= (b_go & b_we) & ~b_be[0];
			sram_dout <= b_data;
			sram_dout_en <= {16{b_go & b_we}};
		end
		2'd1: begin
			if (sa_rd) begin a_qm <= din_r; a_hi_q <= a_hi; end
			if (sa_rd && a_ram) ram_m <= a_hi ? din_r[15:8] : din_r[7:0];
			sa_rd <= 0;
		end
		2'd2: begin
			// slot B's read, taken at E2 (in din_r at E3)
			// slot A starts
			sram_a    <= a_byte[21:1];
			a_hi      <= a_byte[0];
			a_we      <= a_wr;
			sa_rd     <= ~a_wr;
			a_ram     <= a_isram & ~a_wr;
			sram_ub_n <= a_wr & ~a_byte[0];
			sram_lb_n <= a_wr &  a_byte[0];
			sram_dout <= {a_wd, a_wd};
			sram_dout_en <= {16{a_wr}};
		end
		2'd3: begin
			if (sb_rd) b_qm <= din_r;
			sb_rd <= 0;
		end
	endcase
end
// WE and OE on the falling edges: half a step after a slot begins, WE low
// for a step; OE low half a step after the address, until the next slot's
// address
always @(negedge clk_mem) begin
	case (ph)
		2'd0: begin sram_we_n <= ~sb_we; sram_oe_n <= sb_we; end   // (after E0: slot B)
		2'd1: sram_we_n <= 1'b1;
		2'd2: begin sram_we_n <= ~a_we;  sram_oe_n <= a_we; end    // (after E2: slot A)
		2'd3: sram_we_n <= 1'b1;
	endcase
end

// into clk_sys: slot A's byte (a_qm, from E1) at the next edge: two edges
// after the address; slot B's word (b_qm, from E3) at the next edge
reg [7:0] qa_r = 0, qram_r = 0;
always @(posedge clk_sys) begin qa_r <= a_hi_q ? a_qm[15:8] : a_qm[7:0]; qram_r <= ram_m; end
assign qa   = qa_r;
assign qram = qram_r;
assign b_q = b_qm;

endmodule

// One-pole low-pass (next_io.v's lowpass1 for 14.3 MHz): acc moves towards
// x by (x - acc / 2^8) x b each clock: b = 2 puts the pole at 17.8 kHz,
// b = 1 at 8.9 kHz.
(* use_dsp = "yes" *)
module lowpass_a78
(
	input                    clk,
	input             [1:0]  mode,     // 0 off, 1 light (17.8 kHz), 2 strong (8.9 kHz)
	input      signed [15:0] x,
	output reg signed [15:0] y = 0
);
reg  signed [24:0] acc = 0;
wire signed [16:0] d = $signed({x[15], x}) - $signed(acc[24:8]);
always @(posedge clk) begin
	acc <= acc + d * $signed({1'b0, mode[0], ~mode[0]});
	y   <= mode != 0 ? acc[23:8] : x;
end
endmodule

// Start, held back a little (above): through when held 0.1 s without Z;
// a shorter press (no Z) goes through for 0.1 s when let go
module start_gate
(
	input      clk,
	input      start,
	input      z,
	output reg out = 0
);
localparam [20:0] T = 21'd1430000;   // 0.1 s at 14.3 MHz
reg [20:0] held = 0, pulse = 0;
reg        zs = 0, was = 0;
always @(posedge clk) begin
	was <= start;
	if (start) begin
		if (z) zs <= 1;
		if (held != T) held <= held + 1'd1;
	end
	else begin
		if (was && !zs && held != T) pulse <= T;
		held <= 0;
		zs   <= 0;
	end
	if (pulse != 0) pulse <= pulse - 1'd1;
	out <= (start && held == T && !zs && !z) || pulse != 0;
end
endmodule
