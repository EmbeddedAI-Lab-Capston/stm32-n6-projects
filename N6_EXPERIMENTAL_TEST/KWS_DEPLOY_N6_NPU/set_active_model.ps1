#requires -Version 5
# KWS_DEPLOY_N6 — wisdm_cnn1d / wisdm_mlp arasında geçiş:
# model_blobs/<model>/* → AppliNonSecure altına kopyala + main.c'de ACTIVE_MODEL güncelle.
param(
  [Parameter(Mandatory=$true)]
  [ValidateSet('wisdm_cnn1d_int8','wisdm_mlp_int8')]
  [string]$Model
)

$ErrorActionPreference = 'Stop'
$root = 'd:\kodlama\Stm32Workplace\N6_EXPERIMENTAL_TEST\KWS_DEPLOY_N6_NPU'
$mb   = "$root\model_blobs\$Model"
$ans  = "$root\AppliNonSecure"

Copy-Item "$mb\network.c"                              "$ans\X-CUBE-AI\App\network.c"                   -Force
Copy-Item "$mb\network.h"                              "$ans\X-CUBE-AI\App\network.h"                   -Force
Copy-Item "$mb\stai_network.c"                         "$ans\X-CUBE-AI\App\stai_network.c"              -Force
Copy-Item "$mb\stai_network.h"                         "$ans\X-CUBE-AI\App\stai_network.h"              -Force
Copy-Item "$mb\Core\Src\npu_weights_blob_axisram5.c"   "$ans\Core\Src\npu_weights_blob_axisram5.c"      -Force
Copy-Item "$mb\Core\Inc\npu_weights_blob_axisram5.h"   "$ans\Core\Inc\npu_weights_blob_axisram5.h"      -Force

$activeMap = @{
  'wisdm_cnn1d_int8' = 'MODEL_WISDM_CNN1D'
  'wisdm_mlp_int8'   = 'MODEL_WISDM_MLP'
}
$active = $activeMap[$Model]
$main_c = "$ans\Core\Src\main.c"
$txt = Get-Content -Raw $main_c
$new = $txt -replace '(?m)^#define ACTIVE_MODEL\s+MODEL_\w+\s*$', "#define ACTIVE_MODEL  $active"
Set-Content -Path $main_c -Value $new -NoNewline

"set_active_model done: $Model -> ACTIVE_MODEL=$active"
