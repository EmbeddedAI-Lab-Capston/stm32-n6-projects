/* CPU SW build: NPU yok, weight blob yok. Sadece RAMCFG/clock enable yapıyoruz
   (CACHEAXI ve AXISRAM clock'ları zaten varsayılan açık ama emniyet için bırakıldı). */

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "app_x-cube-ai.h"
#include "main.h"

void MX_X_CUBE_AI_Init(void)
{
  __HAL_RCC_AXISRAM2_MEM_CLK_ENABLE();
  __HAL_RCC_AXISRAM3_MEM_CLK_ENABLE();
  __HAL_RCC_AXISRAM4_MEM_CLK_ENABLE();
  __HAL_RCC_AXISRAM5_MEM_CLK_ENABLE();
  __HAL_RCC_AXISRAM6_MEM_CLK_ENABLE();
  RAMCFG_SRAM2_AXI->CR &= ~RAMCFG_CR_SRAMSD;
  RAMCFG_SRAM3_AXI->CR &= ~RAMCFG_CR_SRAMSD;
  RAMCFG_SRAM4_AXI->CR &= ~RAMCFG_CR_SRAMSD;
  RAMCFG_SRAM5_AXI->CR &= ~RAMCFG_CR_SRAMSD;
  RAMCFG_SRAM6_AXI->CR &= ~RAMCFG_CR_SRAMSD;
}

void MX_X_CUBE_AI_Process(void) { /* no-op */ }

#ifdef __cplusplus
}
#endif
