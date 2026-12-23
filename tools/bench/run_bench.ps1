# CPU-core benchmark in the MPLAB PIC32MZ simulator: XT (8088) vs AT (286).
# Same guest x86 code on both cores; prints CP0 ticks (SYSCLK/2).
# Guest RAM 256..640 KB is the PSRAM: each project's own aps6404l.c cache
# runs over the psram_sim.c chip model (SPI wire time is modelled).
#   powershell -ExecutionPolicy Bypass -File tools\bench\run_bench.ps1 [-Cores at]
# The simulator is slow: the whole run takes ~85 minutes (AT alone ~30).
# 'xt' needs the separate PC_XT project next to this repository (not included)
param([string[]]$Cores = @('at'))
$ErrorActionPreference = 'Continue'	# xc32/mdb print info lines on stderr
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$out  = Join-Path $env:TEMP 'pc_at_bench'
New-Item -ItemType Directory -Force $out | Out-Null

# XC32 location: set XC32_BIN, e.g. 'C:\Program Files\Microchip\xc32\v4.21\bin'
$xcbin = if ($env:XC32_BIN) { $env:XC32_BIN } else { 'C:\Program Files\Microchip\xc32\v4.21\bin' }
$cc  = Join-Path $xcbin 'xc32-gcc.exe'
$mdb = 'C:\Program Files\Microchip\MPLABX\v6.20\mplab_platform\bin\mdb.bat'
$dfp = '-mdfp=C:/Program Files/Microchip/MPLABX/v6.20/packs/Microchip/PIC32MZ-EF_DFP/1.4.168'
$at  = Join-Path $here '..\..\firmware\PC_AT.X\Source' | Resolve-Path
$xt  = Join-Path $here '..\..\PC_XT\PC_XT.X\Source' | Resolve-Path
$ld  = '-Wl,--defsym,_min_heap_size=0,--defsym,_min_stack_size=4096'
$common = @('-mprocessor=32MZ2048EFH100', '-O3', '-fno-common', '-DTESTING', $dfp)

# copy of aps6404l.c with the SPI transfers routed to the chip model
function New-PsramCopy($src, $dst)
{
	$t = Get-Content -Raw $src
	$t = $t.Replace('static void psram_raw_read(uint32_t addr, uint8_t *dst, uint32_t len)',
		"void bench_wire_read(uint32_t, uint8_t *, uint32_t);`n" +
		"static void psram_raw_read(uint32_t addr, uint8_t *dst, uint32_t len) { bench_wire_read(addr, dst, len); }`n" +
		'static void __attribute__((unused)) psram_raw_read_hw(uint32_t addr, uint8_t *dst, uint32_t len)')
	$t = $t.Replace('static void psram_raw_write(uint32_t addr, const uint8_t *src, uint32_t len)',
		"void bench_wire_write(uint32_t, const uint8_t *, uint32_t);`n" +
		"static void psram_raw_write(uint32_t addr, const uint8_t *src, uint32_t len) { bench_wire_write(addr, src, len); }`n" +
		'static void __attribute__((unused)) psram_raw_write_hw(uint32_t addr, const uint8_t *src, uint32_t len)')
	if ($t -notmatch 'bench_wire_read\(addr' -or $t -notmatch 'bench_wire_write\(addr') { throw "patch failed: $src" }
	$t += "`nvoid bench_psram_enable(void) { psram_ok = 1; cache_reset(); }`n"
	Set-Content -Encoding ascii $dst $t
}
New-PsramCopy "$at\PSRAM\aps6404l.c" "$out\aps_at.c"
New-PsramCopy "$xt\PSRAM\aps6404l.c" "$out\aps_xt.c"

& $cc @common -DCORE_AT=1 "-I$at" "-I$at/AT" "-I$at/286" "-I$at/PSRAM" "-I$at/Graphics" "-I$at/EBI" "-I$at/fatfs" `
	-o "$out\at.elf" "$here\bench_main.c" "$here\stubs.c" "$here\psram_sim.c" "$out\aps_at.c" `
	"$at\286\i286.c" "$at\286\i286_pm.c" $ld
& $cc @common -DCORE_AT=0 "-I$xt" "-I$xt/XT" "-I$xt/8088" "-I$xt/PSRAM" "-I$xt/Graphics" "-I$xt/EBI" "-I$xt/fatfs" `
	-o "$out\xt.elf" "$here\bench_main.c" "$here\stubs.c" "$here\psram_sim.c" "$out\aps_xt.c" `
	"$xt\8088\i8088.c" $ld

$res = @{}
foreach ($core in $Cores) {
	$script = Join-Path $out "$core.mdb"
	$prints = (0..4 | ForEach-Object { "print bench_cpu$_`nprint bench_spi$_`nprint bench_fill$_`nprint bench_wb$_" }) -join "`n"
	@"
device PIC32MZ2048EFH100
hwtool SIM
program "$out\$core.elf"
break bench_end
run
wait 2400000
print bench_done
print bench_check
print bench_pcheck
print bench_ok3
print bench_ok4
$prints
quit
"@ | Out-File -Encoding ascii $script
	$lines = & $mdb $script 2>&1 | ForEach-Object { "$_" }
	$lines | Out-File -Encoding utf8 (Join-Path $out "$core.log")
	$res[$core] = @($lines | ForEach-Object { $_.Trim() } | Where-Object { $_ -match '^\d+$' })
}

$names = 'mix, SRAM', 'REP MOVSW 4K, SRAM', 'mix, PSRAM', 'REP MOVSW 4K, PSRAM', 'REP MOVSW 48K, PSRAM (misses)'
$insns = 1 + 2000 * 11
$tot = @{}
foreach ($core in $Cores) {
	$v = $res[$core]
	if ($v.Count -lt 25 -or $v[0] -ne '1') { Write-Host "$core : run did not finish ($v)"; continue }
	'{0}: check SRAM AX={1}, PSRAM AX={2}; copy 4K {3}, copy 48K {4} (1 = data ok)' -f $core.ToUpper(), $v[1], $v[2], $v[3], $v[4]
	$tot[$core] = @()
	for ($t = 0; $t -lt 5; $t++) {
		$cpu = [double]$v[5 + 4 * $t]; $wire = [double]$v[6 + 4 * $t]
		$fills = $v[7 + 4 * $t]; $wb = $v[8 + 4 * $t]
		$sum = $cpu + $wire
		$tot[$core] += $sum
		$extra = ''
		if ($t -eq 0 -or $t -eq 2) { $extra = '  = {0:N2} M insn/s' -f (126e6 / ($sum / $insns) / 1e6) }
		'  {0,-30} cpu {1,9}  spi {2,9}  total {3,9} ticks  ({4} fills, {5} B written back){6}' -f `
			$names[$t], $cpu, $wire, $sum, $fills, $wb, $extra
	}
}
if ($tot['xt'] -and $tot['at']) {
	'AT vs XT (total time, >1 = AT faster):'
	for ($t = 0; $t -lt 5; $t++) { '  {0,-30} x{1:N2}' -f $names[$t], ($tot['xt'][$t] / $tot['at'][$t]) }
}

