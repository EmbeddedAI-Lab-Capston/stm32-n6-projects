#requires -Version 5
# Tek model için: clean + build + flash + UART capture
# Bağımsız çalışır; gdbserver başlatır, gdb script ile flash eder, log yakalar.
param(
  [Parameter(Mandatory=$true)]
  [ValidateSet('anomaly_cnn_int8','anomaly_mlp_int8','weather_cnn_int8','weather_mlp_int8')]
  [string]$Model,
  [int]$CaptureSeconds = 12
)

$ErrorActionPreference = 'Continue'
$root  = 'd:\kodlama\Stm32Workplace\N6_EXPERIMENTAL_TEST\KWS_BASINC_N6_NPU'
$gcc_bin   = 'C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.win32_1.0.100.202602081740\tools\bin'
$make_bin  = 'C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.make.win32_2.2.100.202601091506\tools\bin'
$gdbserver = 'C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.stlink-gdb-server.win32_2.2.400.202601091506\tools\bin\ST-LINK_gdbserver.exe'
$cubeprog  = 'C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.cubeprogrammer.win32_2.2.400.202601091506\tools\bin'
$gdb       = 'C:\ST\STM32CubeIDE_2.1.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.win32_1.0.100.202602081740\tools\bin\arm-none-eabi-gdb.exe'

$env:PATH = "$gcc_bin;$make_bin;" + $env:PATH

"==== $Model ===="

# 1) Model swap
& "$root\set_active_model.ps1" -Model $Model

# 2) Clean + Build AppliNonSecure
Set-Location "$root\AppliNonSecure\Debug"
make clean 2>&1 | Out-Null
$build = make -j4 all 2>&1
$ec = $LASTEXITCODE
"build EXIT=$ec"
if ($ec -ne 0) {
  "BUILD FAILED -- last 20 lines:"
  ($build -join "`n") -split "`n" | Select-Object -Last 20
  exit 1
}
$elf = Get-Item 'KWS_N6_FINAL_AppliNonSecure.elf'
"ELF: $($elf.Length) bytes"

# 3) Stop any running gdbserver / gdb / uart_logger
Get-Process ST-LINK_gdbserver,arm-none-eabi-gdb -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -like '*uart_logger*' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
Start-Sleep 3

# 4) Start UART logger detached
$log_file = "$root\uart_$Model.log"
Remove-Item $log_file -ErrorAction SilentlyContinue
Start-Process powershell -ArgumentList @('-NoProfile','-WindowStyle','Hidden','-File','d:\kodlama\Stm32Workplace\N6_EXPERIMENTAL_TEST\KWS_BASINC_N6_NPU\uart_logger_v2.ps1','-LogFile',$log_file) -PassThru | Out-Null
Start-Sleep 3
"logger started, log_file=$log_file"

# 5) Start gdbserver detached
Start-Process -FilePath $gdbserver -ArgumentList @('-p','61234','-l','1','-v','-s','-d','-k','-m','1','-cp',$cubeprog,'-e') -RedirectStandardOutput "$root\gdbserver_$Model.log" -RedirectStandardError "$root\gdbserver_$Model.err" -WindowStyle Hidden -PassThru | Out-Null
Start-Sleep 4
"gdbserver started"

# 6) Run gdb flash script -- blocks until SIGTRAP (program ends)
Set-Location $root
$start = Get-Date
$gdbout = & $gdb -batch -x 'run_v5.gdb' 2>&1 | Out-String
$elapsed = (Get-Date) - $start
"gdb done elapsed=$([math]::Round($elapsed.TotalSeconds,1))s exit=$LASTEXITCODE"

# 7) Wait for UART output (program already ran during gdb session)
Start-Sleep $CaptureSeconds

# 8) Stop logger + gdbserver
Get-Process ST-LINK_gdbserver,arm-none-eabi-gdb -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -like '*uart_logger*' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
Start-Sleep 1

"---uart log ($Model)---"
if (Test-Path $log_file) {
  Get-Content $log_file | Select-Object -Last 50
} else {
  "NO UART LOG"
}
"---done $Model---"
