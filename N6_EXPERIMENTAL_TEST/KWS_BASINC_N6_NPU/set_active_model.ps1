#requires -Version 5
# Belirtilen modeli aktif yap: model_blobs/<model>/* dosyalarını ilgili yerlere kopyala,
# main.c'deki "#define ACTIVE_MODEL MODEL_<X>" satırını güncelle.
param(
  [Parameter(Mandatory=$true)]
  [ValidateSet('anomaly_cnn_int8','anomaly_mlp_int8','weather_cnn_int8','weather_mlp_int8')]
  [string]$Model
)

$ErrorActionPreference = 'Stop'
$root = 'd:\kodlama\Stm32Workplace\N6_EXPERIMENTAL_TEST\KWS_BASINC_N6_NPU'
$mb   = "$root\model_blobs\$Model"
$ans  = "$root\AppliNonSecure"

# Dosya swap
Copy-Item "$mb\network.c"                   "$ans\X-CUBE-AI\App\network.c"                   -Force
Copy-Item "$mb\network.h"                   "$ans\X-CUBE-AI\App\network.h"                   -Force
Copy-Item "$mb\stai_network.c"              "$ans\X-CUBE-AI\App\stai_network.c"              -Force
Copy-Item "$mb\stai_network.h"              "$ans\X-CUBE-AI\App\stai_network.h"              -Force
Copy-Item "$mb\Core\Src\npu_weights_blob_axisram5.c" "$ans\Core\Src\npu_weights_blob_axisram5.c" -Force
Copy-Item "$mb\Core\Inc\npu_weights_blob_axisram5.h" "$ans\Core\Inc\npu_weights_blob_axisram5.h" -Force

# ACTIVE_MODEL #define'ını main.c'de güncelle
$activeMap = @{
  'anomaly_cnn_int8' = 'MODEL_ANOMALY_CNN'
  'anomaly_mlp_int8' = 'MODEL_ANOMALY_MLP'
  'weather_cnn_int8' = 'MODEL_WEATHER_CNN'
  'weather_mlp_int8' = 'MODEL_WEATHER_MLP'
}
$active = $activeMap[$Model]
$main_c = "$ans\Core\Src\main.c"
$txt = Get-Content -Raw $main_c
$new = $txt -replace '(?m)^#define ACTIVE_MODEL\s+MODEL_\w+\s*$', "#define ACTIVE_MODEL  $active"
Set-Content -Path $main_c -Value $new -NoNewline

"set_active_model done: $Model -> ACTIVE_MODEL=$active"
