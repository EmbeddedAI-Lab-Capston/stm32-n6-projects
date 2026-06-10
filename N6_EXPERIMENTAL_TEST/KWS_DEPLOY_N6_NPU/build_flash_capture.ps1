#requires -Version 5
# KWS_DEPLOY_N6 tek model build+flash+UART capture pipeline.
# Önce model swap, sonra clean+build (3 ELF), flash via gdb+gdbserver, UART log.
param(
  [Parameter(Mandatory=$true)]
  [ValidateSet('wisdm_cnn1d_int8','wisdm_mlp_int8')]
  [string]$Model,
  [int]$CaptureSeconds = 25
)

$ErrorActionPreference = 'Continue'
$root  = 'd:\kodlama\Stm32Workplace\N6_EXPERIMENTAL_TEST\KWS_DEPLOY_N6_NPU'
$gcc_bin   = 'C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.win32_1.0.100.202602081740\tools\bin'
$make_bin  = 'C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.make.win32_2.2.100.202601091506\tools\bin'
$gdbserver = 'C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.stlink-gdb-server.win32_2.2.400.202601091506\tools\bin\ST-LINK_gdbserver.exe'
$cubeprog  = 'C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.cubeprogrammer.win32_2.2.400.202601091506\tools\bin'
$gdb       = 'C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.win32_1.0.100.202602081740\tools\bin\arm-none-eabi-gdb.exe'

$env:PATH = "$gcc_bin;$make_bin;" + $env:PATH

"==== $Model ===="

# 1) Model swap
& "$root\set_active_model.ps1" -Model $Model

# 2) Build FSBL + AppliSecure + AppliNonSecure (only AppliNonSecure full-clean)
foreach ($part in @('FSBL','AppliSecure','AppliNonSecure')) {
  Set-Location "$root\$part\Debug"
  "==> building $part"
  if ($part -eq 'AppliNonSecure') {
    make clean 2>&1 | Out-Null
  }
  $build = make -j4 all 2>&1
  $ec = $LASTEXITCODE
  "$part build EXIT=$ec"
  if ($ec -ne 0) {
    "$part BUILD FAILED -- last 30 lines:"
    ($build -join "`n") -split "`n" | Select-Object -Last 30
    exit 1
  }
}
$elf = Get-Item "$root\AppliNonSecure\Debug\KWS_N6_FINAL_AppliNonSecure.elf" -ErrorAction SilentlyContinue
if ($elf) { "ELF AppliNonSecure: $($elf.Length) bytes" }

# 3) Stop any running gdbserver / gdb / uart_logger
Get-Process ST-LINK_gdbserver,arm-none-eabi-gdb -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -like '*uart_logger*' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
Start-Sleep 3

# 4) UART logger detached
$log_file = "$root\uart_$Model.log"
Remove-Item $log_file -ErrorAction SilentlyContinue
Start-Process powershell -ArgumentList @('-NoProfile','-WindowStyle','Hidden','-File',"$root\uart_logger_v2.ps1",'-LogFile',$log_file) -PassThru | Out-Null
Start-Sleep 3
"logger started, log_file=$log_file"

# 5) gdbserver detached
Start-Process -FilePath $gdbserver -ArgumentList @('-p','61234','-l','1','-v','-s','-d','-k','-m','1','-cp',$cubeprog,'-e') -RedirectStandardOutput "$root\gdbserver_$Model.log" -RedirectStandardError "$root\gdbserver_$Model.err" -WindowStyle Hidden -PassThru | Out-Null
Start-Sleep 4
"gdbserver started"

# 6) GDB flash script (blocking)
Set-Location $root
$start = Get-Date
$gdbout = & $gdb -batch -x 'run_v5.gdb' 2>&1 | Out-String
$elapsed = (Get-Date) - $start
"gdb done elapsed=$([math]::Round($elapsed.TotalSeconds,1))s exit=$LASTEXITCODE"

# 7) Wait for UART output (program running)
Start-Sleep $CaptureSeconds

# 8) Stop logger + gdbserver
Get-Process ST-LINK_gdbserver,arm-none-eabi-gdb -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -like '*uart_logger*' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
Start-Sleep 1

"---uart log ($Model) -- last 100 lines---"
if (Test-Path $log_file) {
  Get-Content $log_file | Select-Object -Last 100
} else {
  "NO UART LOG"
}
"---done $Model---"
