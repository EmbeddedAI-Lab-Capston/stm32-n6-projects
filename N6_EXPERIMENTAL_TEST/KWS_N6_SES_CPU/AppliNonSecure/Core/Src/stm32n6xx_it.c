/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    stm32n6xx_it.c
  * @brief   Interrupt Service Routines.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "stm32n6xx_it.h"
/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN TD */

/* USER CODE END TD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/* External variables --------------------------------------------------------*/
extern DMA_HandleTypeDef handle_GPDMA1_Channel0;
extern SAI_HandleTypeDef hsai_BlockB1;
/* USER CODE BEGIN EV */

/* USER CODE END EV */

/******************************************************************************/
/*           Cortex Processor Interruption and Exception Handlers          */
/******************************************************************************/
/**
  * @brief This function handles Memory management fault.
  */
void MemManage_Handler(void)
{
  /* USER CODE BEGIN MemoryManagement_IRQn 0 */

  /* USER CODE END MemoryManagement_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_MemoryManagement_IRQn 0 */
    /* USER CODE END W1_MemoryManagement_IRQn 0 */
  }
}

/**
  * @brief This function handles Undefined instruction or illegal state.
  */
void UsageFault_Handler(void)
{
  /* USER CODE BEGIN UsageFault_IRQn 0 */

  /* USER CODE END UsageFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_UsageFault_IRQn 0 */
    /* USER CODE END W1_UsageFault_IRQn 0 */
  }
}

/**
  * @brief This function handles Secure fault.
  */
void SecureFault_Handler(void)
{
  /* USER CODE BEGIN SecureFault_IRQn 0 */

  /* USER CODE END SecureFault_IRQn 0 */
  while (1)
  {
    /* USER CODE BEGIN W1_SecureFault_IRQn 0 */
    /* USER CODE END W1_SecureFault_IRQn 0 */
  }
}

/**
  * @brief This function handles System service call via SWI instruction.
  */
void SVC_Handler(void)
{
  /* USER CODE BEGIN SVCall_IRQn 0 */

  /* USER CODE END SVCall_IRQn 0 */
  /* USER CODE BEGIN SVCall_IRQn 1 */

  /* USER CODE END SVCall_IRQn 1 */
}

/**
  * @brief This function handles Pendable request for system service.
  */
void PendSV_Handler(void)
{
  /* USER CODE BEGIN PendSV_IRQn 0 */

  /* USER CODE END PendSV_IRQn 0 */
  /* USER CODE BEGIN PendSV_IRQn 1 */

  /* USER CODE END PendSV_IRQn 1 */
}

/**
  * @brief This function handles System tick timer.
  */
void SysTick_Handler(void)
{
  /* USER CODE BEGIN SysTick_IRQn 0 */

  /* USER CODE END SysTick_IRQn 0 */
  HAL_IncTick();
  /* USER CODE BEGIN SysTick_IRQn 1 */

  /* USER CODE END SysTick_IRQn 1 */
}

/******************************************************************************/
/* STM32N6xx Peripheral Interrupt Handlers                                    */
/* Add here the Interrupt Handlers for the used peripherals.                  */
/* For the available peripheral interrupt handler names,                      */
/* please refer to the startup file (startup_stm32n6xx.s).                    */
/******************************************************************************/

/**
  * @brief This function handles GPDMA1 Channel 0 global interrupt.
  */
void GPDMA1_Channel0_IRQHandler(void)
{
  /* USER CODE BEGIN GPDMA1_Channel0_IRQn 0 */

  /* USER CODE END GPDMA1_Channel0_IRQn 0 */
  HAL_DMA_IRQHandler(&handle_GPDMA1_Channel0);
  /* USER CODE BEGIN GPDMA1_Channel0_IRQn 1 */

  /* USER CODE END GPDMA1_Channel0_IRQn 1 */
}

/**
  * @brief This function handles Serial Audio Interface 1 block B interrupt.
  */
void SAI1_B_IRQHandler(void)
{
  /* USER CODE BEGIN SAI1_B_IRQn 0 */

  /* USER CODE END SAI1_B_IRQn 0 */
  HAL_SAI_IRQHandler(&hsai_BlockB1);
  /* USER CODE BEGIN SAI1_B_IRQn 1 */

  /* USER CODE END SAI1_B_IRQn 1 */
}

/* USER CODE BEGIN 1 */
/* LL_ATON ASYNC mode: NPU done IRQ. ATON_STD_IRQ_LINE=0 → NPU0 IRQ.
   LL_ATON middleware ll_aton_runtime.c:941'de NPU0_IRQHandler'ı STRONG
   olarak tanımlamış — startup'taki weak NPU0_IRQHandler→Default_Handler
   binding'ini override ediyor. Bizim duplicate tanım GEREKSİZ ve linker
   error verir. Sadece NVIC enable yeter (main.c npu_runtime_init). */

/* Fault diagnostic globalleri — startup asm Default_Handler tarafından
   yazılır. C'de tanımlı (debug info IDE Expression panel için zorunlu). */
volatile uint32_t g_last_ipsr     = 0;
volatile uint32_t g_last_savedpc  = 0;
volatile uint32_t g_last_savedlr  = 0;
volatile uint32_t g_last_savedpsr = 0;
volatile uint32_t g_last_cfsr     = 0;
volatile uint32_t g_last_hfsr     = 0;
volatile uint32_t g_last_mmfar    = 0;
volatile uint32_t g_last_bfar     = 0;
/* NPU runtime step tracker — ll_aton_runtime.c LL_ATON_RT_RunEpochBlock
   içine yerleştirilmiş STEP() makro tarafından her noktada güncellenir. */
volatile uint32_t g_npu_step      = 0;
volatile uint32_t g_npu_step_max  = 0;
/* Force-keep linker garbage collect etmesin */
__attribute__((used)) static volatile uint32_t * const _dbg_keep[] = {
    &g_last_ipsr, &g_last_savedpc, &g_last_savedlr, &g_last_savedpsr,
    &g_last_cfsr, &g_last_hfsr, &g_last_mmfar, &g_last_bfar,
    &g_npu_step, &g_npu_step_max,
};
/* USER CODE END 1 */
