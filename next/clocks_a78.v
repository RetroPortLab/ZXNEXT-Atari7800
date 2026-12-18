// NEXT7800 clock generation for the ZX Spectrum Next (Artix-7)
//
// NEXTMegaCD's scheme (clocks_md.v): integer HDMI clocks off the oscillator,
// and the console's clock made from the pixel clock so that its lines and
// the output's lines keep step, with no frame buffer.
//
//   pllv: 50 MHz x 27 = 1350 MHz VCO
//     clk_pix  = 27.000 MHz   720x480p pixel clock (CEA exact)
//     clk_pix5 = 135.00 MHz   480p HDMI serialiser
//     clk_ph   = clk_pix, +27 deg (2.8 ns): VGA DAC data
//   mmcm78: 27 MHz x 28.375 = 766.125 MHz VCO, / 53.625 = 14.2867 MHz
//     = 27 x 908/1716: a 7800 line (MARIA: 454 x 2 = 908 clocks) lasts
//     exactly two 858-clock 480p lines, or three 1573-clock 720p lines.
//     (A real NTSC 7800 is 14.3182 MHz: 0.22 % fast.)
//   mmcm26: 27 MHz x 38 = 1026 MHz VCO, / 71.5 = 14.3497 MHz
//     = 27 x 912/1716: a 2600 line (TIA: 228 x 4 = 912 clocks), the same
//     two or three output lines (0.22 % slow).
//   mmcm_s: the one of the two that the game wants (sel26, BUFGMUX_CTRL),
//     x 64 (VCO about 915 MHz): clk_sys (/ 64) and clk_mem (/ 16, four
//     times clk_sys and in phase with it: the SRAM's sequencer)
//   pll:  27 MHz x 55 = 1485 MHz VCO
//     clk_hd   = 74.250 MHz   1280x720p pixel clock (CEA exact)
//     clk_hd5  = 371.25 MHz   720p HDMI serialiser
//
// A change of sel26 (a 2600 game after a 7800 one, or back) switches the
// console clock: mmcm_s is reset for 256 clk_pix clocks and locks again,
// and clk_sys and clk_mem are stopped (BUFGCE) until it has, so nothing
// sees a short or odd clock.  The firmware holds the console in reset
// over the switch and waits for locked.
//
// clk_vid / clk_vid5 are the output's pixel and serialiser clocks: the 480p
// pair, or the 720p pair when sel720 (BUFGMUX_CTRL, glitch free).
//
// GPL-3.0

module clocks_a78
(
	input  clk_50,
	input  sel720,
	input  sel26,          // the console clock for a 2600 game (any clock: synchronised here)
	output clk_sys,
	output clk_mem,
	output clk_pix,
	output clk_ph,
	output clk_vid,
	output clk_vid5,
	output locked,         // the video clocks and both console clocks (not clk_sys: see locked_sys)
	output locked_sys      // clk_sys / clk_mem only
);

wire clk_50b;
BUFG b50 (.I(clk_50), .O(clk_50b));

// ---- 480p clocks: integer PLL off the oscillator
wire vfb, vfb_buf, v0, v1, v2, locked_v;
PLLE2_BASE #(
	.BANDWIDTH      ("OPTIMIZED"),
	.CLKIN1_PERIOD  (20.0),
	.DIVCLK_DIVIDE  (1),
	.CLKFBOUT_MULT  (27),        // VCO 1350 MHz
	.CLKOUT0_DIVIDE (50),        // 27.000 MHz
	.CLKOUT1_DIVIDE (10),        // 135.00 MHz
	.CLKOUT2_DIVIDE (50),        // 27.000 MHz, delayed
	.CLKOUT2_PHASE  (27.0),
	.STARTUP_WAIT   ("FALSE")
) pllv (
	.CLKIN1  (clk_50b),
	.CLKFBIN (vfb_buf),
	.CLKFBOUT(vfb),
	.CLKOUT0 (v0),
	.CLKOUT1 (v1),
	.CLKOUT2 (v2),
	.CLKOUT3 (), .CLKOUT4 (), .CLKOUT5 (),
	.LOCKED  (locked_v),
	.PWRDWN  (1'b0),
	.RST     (1'b0)
);
BUFG bvfb (.I(vfb), .O(vfb_buf));
BUFG b1   (.I(v0), .O(clk_pix));
BUFG b3   (.I(v2), .O(clk_ph));

// ---- the two console clocks, from clk_pix
wire fb78, fb78_buf, c78, locked_78;
MMCME2_BASE #(
	.BANDWIDTH        ("OPTIMIZED"),
	.CLKIN1_PERIOD    (37.037),
	.DIVCLK_DIVIDE    (1),
	.CLKFBOUT_MULT_F  (28.375),  // VCO 766.125 MHz
	.CLKOUT0_DIVIDE_F (53.625),  // 14.2867 MHz
	.STARTUP_WAIT     ("FALSE")
) mmcm78 (
	.CLKIN1   (clk_pix),
	.CLKFBIN  (fb78_buf),
	.CLKFBOUT (fb78),
	.CLKFBOUTB(),
	.CLKOUT0  (c78),
	.CLKOUT0B (),
	.CLKOUT1 (), .CLKOUT1B (), .CLKOUT2 (), .CLKOUT2B (), .CLKOUT3 (), .CLKOUT3B (),
	.CLKOUT4 (), .CLKOUT5 (), .CLKOUT6 (),
	.LOCKED   (locked_78),
	.PWRDWN   (1'b0),
	.RST      (~locked_v)
);
BUFG bfb78 (.I(fb78), .O(fb78_buf));

wire fb26, fb26_buf, c26, locked_26;
MMCME2_BASE #(
	.BANDWIDTH        ("OPTIMIZED"),
	.CLKIN1_PERIOD    (37.037),
	.DIVCLK_DIVIDE    (1),
	.CLKFBOUT_MULT_F  (38.0),    // VCO 1026 MHz
	.CLKOUT0_DIVIDE_F (71.5),    // 14.3497 MHz
	.STARTUP_WAIT     ("FALSE")
) mmcm26 (
	.CLKIN1   (clk_pix),
	.CLKFBIN  (fb26_buf),
	.CLKFBOUT (fb26),
	.CLKFBOUTB(),
	.CLKOUT0  (c26),
	.CLKOUT0B (),
	.CLKOUT1 (), .CLKOUT1B (), .CLKOUT2 (), .CLKOUT2B (), .CLKOUT3 (), .CLKOUT3B (),
	.CLKOUT4 (), .CLKOUT5 (), .CLKOUT6 (),
	.LOCKED   (locked_26),
	.PWRDWN   (1'b0),
	.RST      (~locked_v)
);
BUFG bfb26 (.I(fb26), .O(fb26_buf));

// the choice, made in clk_pix; a change resets mmcm_s for 256 clocks
(* ASYNC_REG = "TRUE" *) reg [1:0] s26 = 0;
reg       s26_q = 0;
reg [8:0] srst = 9'h1FF;
always @(posedge clk_pix) begin
	s26   <= {s26[0], sel26};
	s26_q <= s26[1];
	if (s26_q != s26[1] || !locked_78 || !locked_26) srst <= 9'h1FF;
	else if (srst != 0) srst <= srst - 1'd1;
end
wire c_sel;
BUFGMUX_CTRL msel (.I0(c78), .I1(c26), .S(s26_q), .O(c_sel));

wire fbs, fbs_buf, s0, s1, locked_s;
MMCME2_BASE #(
	.BANDWIDTH        ("OPTIMIZED"),
	.CLKIN1_PERIOD    (70.0),
	.DIVCLK_DIVIDE    (1),
	.CLKFBOUT_MULT_F  (64.0),    // VCO about 915 MHz
	.CLKOUT0_DIVIDE_F (64.0),    // clk_sys
	.CLKOUT1_DIVIDE   (16),      // clk_mem, four times it
	.STARTUP_WAIT     ("FALSE")
) mmcm_s (
	.CLKIN1   (c_sel),
	.CLKFBIN  (fbs_buf),
	.CLKFBOUT (fbs),
	.CLKFBOUTB(),
	.CLKOUT0  (s0),
	.CLKOUT0B (),
	.CLKOUT1  (s1), .CLKOUT1B (), .CLKOUT2 (), .CLKOUT2B (), .CLKOUT3 (), .CLKOUT3B (),
	.CLKOUT4 (), .CLKOUT5 (), .CLKOUT6 (),
	.LOCKED   (locked_s),
	.PWRDWN   (1'b0),
	.RST      (srst[8])
);
BUFG bfbs (.I(fbs), .O(fbs_buf));
// (the clocks stopped while mmcm_s is not locked: its outputs are not to be
// trusted then)
BUFGCE bsys (.I(s0), .CE(locked_s), .O(clk_sys));
BUFGCE bmem (.I(s1), .CE(locked_s), .O(clk_mem));

// ---- 720p: 74.25 MHz and five times it, in phase, from clk_pix
wire pfb, pfb_buf, p0, p1, locked_p;
PLLE2_BASE #(
	.BANDWIDTH      ("OPTIMIZED"),
	.CLKIN1_PERIOD  (37.037),
	.DIVCLK_DIVIDE  (1),
	.CLKFBOUT_MULT  (55),        // VCO 1485 MHz
	.CLKOUT0_DIVIDE (20),        // 74.250 MHz
	.CLKOUT1_DIVIDE (4),         // 371.25 MHz
	.STARTUP_WAIT   ("FALSE")
) pll (
	.CLKIN1  (clk_pix),
	.CLKFBIN (pfb_buf),
	.CLKFBOUT(pfb),
	.CLKOUT0 (p0),
	.CLKOUT1 (p1),
	.CLKOUT2 (), .CLKOUT3 (), .CLKOUT4 (), .CLKOUT5 (),
	.LOCKED  (locked_p),
	.PWRDWN  (1'b0),
	.RST     (~locked_v)
);
BUFG bpfb (.I(pfb), .O(pfb_buf));

// the output clocks: 480p or 720p
BUFGMUX_CTRL mvid  (.I0(v0), .I1(p0), .S(sel720), .O(clk_vid));
BUFGMUX_CTRL mvid5 (.I0(v1), .I1(p1), .S(sel720), .O(clk_vid5));

assign locked_sys = locked_s;
assign locked = locked_v & locked_78 & locked_26 & locked_p;

endmodule
