# NEXT7800 Vivado build (non-project mode)
#
#   Vivado Tcl Shell:   cd C:/RetroPortLab/NextCores/NEXT7800/next7800/vivado
#                       source build.tcl
#   Command Prompt:     vivado -mode batch -source build.tcl
#
# Output: build/next7800.bit.  Needs Vivado 2020.2 or newer (the free
# edition covers the XC7A35T).  The menu firmware comes ready-built
# (fw/hex/fw_?.hex); a newer fw/build/fw_?.hex from your own build is used
# instead.

set start_dir [pwd]
catch {close_design -quiet}
catch {close_project -quiet}
set part xc7a35tcsg324-2
set root [file normalize [file dirname [info script]]/..]
set out  [file normalize [file dirname [info script]]/build]
set name next7800
puts "NEXT7800: Atari 7800 / 2600 build"
file mkdir $out

# ---- the Next's cores screen shows the name in core.cfg: keep the firmware
# version (fw/main.c) on the end of it
set fh [open $root/fw/main.c r]; set fwsrc [read $fh]; close $fh
if {[regexp {#define VERSION "NEXT7800 ([0-9.]+)"} $fwsrc -> fwver]} {
	set cfgfile $root/sdcard/machines/a7800/core.cfg
	set fh [open $cfgfile r]; fconfigure $fh -translation binary; set cfgtxt [read $fh]; close $fh
	if {[regexp -line {^name=([^\r\n]*)} $cfgtxt -> corename]} {
		regsub {\s+[0-9]+(\.[0-9]+)+\s*$} $corename "" corename
		regsub -line {^name=[^\r\n]*} $cfgtxt "name=$corename $fwver" newtxt
		if {$newtxt ne $cfgtxt} {
			set fh [open $cfgfile w]; fconfigure $fh -translation binary; puts -nonewline $fh $newtxt; close $fh
		}
		puts "core.cfg: name=$corename $fwver"
	}
}

# ---- sources: MiSTer's Atari7800 (rtl/: Kitrinx / Jamie Blanks, MIT), less
# its ARM cartridges, BupChip and composite video (NEXT_NO_ARM,
# NO_ARM_MAPPER, EXTERNAL_CARTRAM).  One compilation unit: detect2600.sv
# first, for the 2600 bank switching names the others use.
set rtl $root/rtl
set sv [list $rtl/detect2600.sv]
foreach f {mos6502_pkg mos6502_alu mos6502_decode mos6502_dp mos6502_ctl mos6502 sally} { lappend sv $rtl/6502/$f.sv }
foreach f {pokey_cells pokey_clkgen pokey_bus pokey_poly pokey_clkdiv pokey_chan pokey_audio pokey_mixer pokey_irq pokey_pots pokey_kbd pokey_serial pokey pokey_adapter} { lappend sv $rtl/Pokey/$f.sv }
foreach f {minnie_poly minnie_wave minnie_regs minnie_datapath minnie_seq minnie_out minnie} { lappend sv $rtl/Minnie/$f.sv }
lappend sv $rtl/SN76489/sn76489.sv
foreach f {DMA maria control video_sync line_ram} { lappend sv $rtl/Maria/$f.sv }
foreach f {jt51_acc jt51_eg jt51_exp2lin jt51_exprom jt51_kon jt51_lfo jt51_lin2exp jt51_mmr jt51_mod jt51_noise_lfsr jt51_noise jt51_op jt51_pg jt51_phinc_rom jt51_phrom jt51_pm jt51_reg jt51_sh jt51_timers jt51_csr_ch jt51_csr_op jt51} { lappend sv $rtl/jt51/$f.v }
foreach f {bram.v cache_ram.v ps2_to_pokey.v souper.v TIA.sv cart.sv banks2600.sv cart2600.sv video_mux.sv RIOT/M6532.sv paddles.sv mapper_fa2.sv lightgun.sv EEPROM_24LC256.sv top.sv} { lappend sv $rtl/$f }
read_verilog -sv $sv
# the ROMs and palettes the core reads with $readmemh, by these names
# (relative to where synthesis runs)
file mkdir $out/rtl/palettes
foreach f {ar.hex ooo.hex mem4.hex} { file copy -force $rtl/$f $out/rtl/ }
foreach f [glob $rtl/palettes/*.hex] { file copy -force $f $out/rtl/palettes/ }
file mkdir $out/rtl/Minnie
foreach f [glob -nocomplain $rtl/Minnie/*.hex] { file copy -force $f $out/rtl/Minnie/ }
# ---- the Next side
read_verilog [list \
	$root/next/a7800next_top.v \
	$root/next/a7800next_core.v \
	$root/next/clocks_a78.v \
	$root/next/video_a78.v \
	$root/next/next_io.v \
	$root/next/host_soc.v \
	$root/next/picorv32.v \
	$root/next/osd.v ]
read_verilog -sv [glob $root/next/hdmi/*.sv]
# the firmware: 14 block RAMs of 1K words, fw_a.hex ... (the newer of a
# local fw/build and the committed fw/hex copy)
set fwdir $root/fw/hex
if {[file exists $root/fw/build/fw_a.hex] && [file mtime $root/fw/build/fw_a.hex] > [file mtime $fwdir/fw_a.hex]} {
	set fwdir $root/fw/build
}
puts "firmware: $fwdir/fw_*.hex"
set mems [list]
foreach f [glob $fwdir/fw_?.hex] { file copy -force $f $out/; lappend mems $out/[file tail $f] }
read_mem $mems

read_xdc $root/vivado/next7800_ks3.xdc

cd $out

# ---- synthesis
synth_design -top a7800next_top -part $part -flatten_hierarchy rebuilt -directive Default -include_dirs [list $rtl] \
	-verilog_define NO_ARM_MAPPER -verilog_define EXTERNAL_CARTRAM -verilog_define NEXT_NO_ARM
write_checkpoint -force $out/post_synth.dcp
report_utilization -file $out/utilization_synth.rpt
# (per module too, so a design that won't place can still be read)
report_utilization -hierarchical -hierarchical_depth 4 -file $out/utilization_synth_hier.rpt

# ---- implementation
opt_design
place_design
phys_opt_design
route_design
write_checkpoint -force $out/post_route.dcp
report_utilization    -file $out/utilization.rpt
report_utilization -hierarchical -hierarchical_depth 4 -file $out/utilization_hier.rpt
report_timing_summary -file $out/timing.rpt -max_paths 20
report_drc            -file $out/drc.rpt

set wns [get_property SLACK [get_timing_paths -max_paths 1 -nworst 1 -setup]]
puts "NEXT7800: worst setup slack $wns ns"
if {$wns < 0} { puts "WARNING: timing not met, see build/timing.rpt" }

# ---- bitstream
set_property BITSTREAM.GENERAL.COMPRESS TRUE [current_design]
write_bitstream -force $out/$name.bit
puts "NEXT7800: wrote $out/$name.bit"
close_design -quiet

cd $start_dir
