#requires -Version 5
# KWS_DEPLOY_N6_CPU CPU SW model swap (no NPU weights blob)
param(
  [Parameter(Mandatory=$true)]
  [ValidateSet('wisdm_cnn1d_int8','wisdm_mlp_int8')]
  [string]$Model
)

$ErrorActionPreference = 'Stop'
$root = 'd:\kodlama\Stm32Workplace\N6_EXPERIMENTAL_TEST\KWS_DEPLOY_N6_CPU'
$src  = "$root\gen_out_cpu\$Model"
$ans  = "$root\AppliNonSecure"

Copy-Item "$src\network.c"        "$ans\X-CUBE-AI\App\network.c"        -Force
Copy-Item "$src\network.h"        "$ans\X-CUBE-AI\App\network.h"        -Force
Copy-Item "$src\network_data.c"   "$ans\X-CUBE-AI\App\network_data.c"   -Force
Copy-Item "$src\network_data.h"   "$ans\X-CUBE-AI\App\network_data.h"   -Force
Copy-Item "$src\network_details.h" "$ans\X-CUBE-AI\App\network_details.h" -Force

$activeMap = @{
  'wisdm_cnn1d_int8' = 'MODEL_WISDM_CNN1D'
  'wisdm_mlp_int8'   = 'MODEL_WISDM_MLP'
}
$active = $activeMap[$Model]
$main_c = "$ans\Core\Src\main.c"
$txt = Get-Content -Raw $main_c
$new = $txt -replace '(?m)^#define ACTIVE_MODEL\s+MODEL_\w+\s*$', "#define ACTIVE_MODEL  $active"
Set-Content -Path $main_c -Value $new -NoNewline

"set_active_model CPU done: $Model -> ACTIVE_MODEL=$active"
