#requires -Version 5
# Tüm 4 model için sırayla swap+build+flash+capture
$ErrorActionPreference = 'Continue'
$root = 'd:\kodlama\Stm32Workplace\N6_EXPERIMENTAL_TEST\KWS_BASINC_N6_NPU'
$models = @('anomaly_cnn_int8','anomaly_mlp_int8','weather_cnn_int8','weather_mlp_int8')

$summary = @()
foreach ($m in $models) {
  "================================================================"
  "==== START $m ===="
  "================================================================"
  & "$root\build_flash_capture.ps1" -Model $m
  # CSV satırını log'dan çek
  $log = "$root\uart_$m.log"
  if (Test-Path $log) {
    $csv_line = (Get-Content $log | Where-Object { $_ -like 'CSV: *' } | Select-Object -First 1)
    if ($csv_line) {
      $summary += $csv_line
    } else {
      $summary += "CSV: # MISSING $m"
    }
  } else {
    $summary += "CSV: # NO_LOG $m"
  }
}
"================================================================"
"==== FINAL CSV LINES ===="
"================================================================"
$summary | ForEach-Object { $_ }
$summary | Set-Content "$root\bench_summary.csv" -NoNewline
"wrote $root\bench_summary.csv"
