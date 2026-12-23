# 286 protected-mode test (tools\bench\pm_test.c) in the MPLAB PIC32MZ simulator.
#   powershell -ExecutionPolicy Bypass -File tools\bench\run_pmtest.ps1
# pm_fail = 0: all checks passed (see the bit list in pm_test.c). ~2 minutes.
$ErrorActionPreference = 'Continue'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$out  = Join-Path $env:TEMP 'pc_at_bench'
New-Item -ItemType Directory -Force $out | Out-Null
# XC32 location: set XC32_BIN, e.g. 'C:\Program Files\Microchip\xc32\v4.21\bin'
$xcbin = if ($env:XC32_BIN) { $env:XC32_BIN } else { 'C:\Program Files\Microchip\xc32\v4.21\bin' }
$cc  = Join-Path $xcbin 'xc32-gcc.exe'
$mdb = 'C:\Program Files\Microchip\MPLABX\v6.20\mplab_platform\bin\mdb.bat'
$dfp = '-mdfp=C:/Program Files/Microchip/MPLABX/v6.20/packs/Microchip/PIC32MZ-EF_DFP/1.4.168'
$at  = Join-Path $here '..\..\firmware\PC_AT.X\Source' | Resolve-Path

# the project's aps6404l.c with SPI routed to the chip model (as run_bench.ps1)
$t = Get-Content -Raw "$at\PSRAM\aps6404l.c"
$t = $t.Replace('static void psram_raw_read(uint32_t addr, uint8_t *dst, uint32_t len)',
	"void bench_wire_read(uint32_t, uint8_t *, uint32_t);`n" +
	"static void psram_raw_read(uint32_t addr, uint8_t *dst, uint32_t len) { bench_wire_read(addr, dst, len); }`n" +
	'static void __attribute__((unused)) psram_raw_read_hw(uint32_t addr, uint8_t *dst, uint32_t len)')
$t = $t.Replace('static void psram_raw_write(uint32_t addr, const uint8_t *src, uint32_t len)',
	"void bench_wire_write(uint32_t, const uint8_t *, uint32_t);`n" +
	"static void psram_raw_write(uint32_t addr, const uint8_t *src, uint32_t len) { bench_wire_write(addr, src, len); }`n" +
	'static void __attribute__((unused)) psram_raw_write_hw(uint32_t addr, const uint8_t *src, uint32_t len)')
$t += "`nvoid bench_psram_enable(void) { psram_ok = 1; cache_reset(); }`n"
Set-Content -Encoding ascii "$out\aps_pm.c" $t

& $cc -mprocessor=32MZ2048EFH100 -O3 -fno-common -DTESTING $dfp -DCORE_AT=1 `
	"-I$at" "-I$at/AT" "-I$at/286" "-I$at/PSRAM" "-I$at/Graphics" "-I$at/EBI" "-I$at/fatfs" `
	-o "$out\pm.elf" "$here\pm_test.c" "$here\stubs.c" "$here\psram_sim.c" "$out\aps_pm.c" `
	"$at\286\i286.c" "$at\286\i286_pm.c" '-Wl,--defsym,_min_heap_size=0,--defsym,_min_stack_size=4096'
if (-not (Test-Path "$out\pm.elf")) { 'build failed'; exit 1 }

@"
device PIC32MZ2048EFH100
hwtool SIM
program "$out\pm.elf"
break bench_end
run
wait 600000
print pm_done
print pm_fail
print pm_cpl1
print pm_cs1
print /x pm_v
quit
"@ | Out-File -Encoding ascii "$out\pm.mdb"
$lines = & $mdb "$out\pm.mdb" 2>&1 | ForEach-Object { "$_" }
$lines | Out-File -Encoding utf8 "$out\pm.log"
$v = @($lines | ForEach-Object { $_.Trim() } | Where-Object { $_ -match '^\d+$' })
$names = 'MOV ES -> #NP restart', 'LAR on P=0', 'XMS at 2 MB', 'CALL FAR to P=0 code',
	'#NP error codes', 'RETF to ring 3', 'IRQ in ring 3', 'INT 81h ring 3 -> 0',
	'no unexpected #GP/#DF', 'ends in ring 0 HLT'
if ($v.Count -lt 2 -or $v[0] -ne '1') { "did not finish: $v"; exit 1 }
$fail = [int]$v[1]
for ($i = 0; $i -lt $names.Count; $i++) {
	'{0,-26} {1}' -f $names[$i], $(if ($fail -band (1 -shl $i)) { 'FAIL' } else { 'ok' })
}
"pm_cpl1=$($v[2]) pm_cs1=$($v[3])"
$lines | Select-String -Pattern 'pm_v' -Context 0, 1 | ForEach-Object { $_.Context.PostContext }
