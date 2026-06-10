/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

#define VECT_TAB_NS_OFFSET  0x00400
#define VTOR_TABLE_NS_START_ADDR (SRAM2_AXI_BASE_NS|VECT_TAB_NS_OFFSET)

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
static void NonSecure_Init(void);
static void MX_GPDMA1_Init(void);
static void SystemIsolation_Config(void);
/* USER CODE BEGIN PFP */
/* PORTED FROM FSBL: Dev Boot Mode'da FSBL atlandığı için bu init'ler
   boşta kalır. Phase 3 testinde DMA için fark yaratmadı (silinmedi
   çünkü idempotent guard'lı, regresyon riski yok, FSBL bypass riski
   sıfırlanmış olarak kalıyor). */
static void FSBL_PORT_SystemClock_Config(void);
static void FSBL_PORT_MX_GPIO_Init(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */
  /* n6_ai_project referansında bu blok yok — agresif DEMCR + NVIC mass
     disable + XSPI clk söndürme NPU peripheral state'ini de bozuyordu
     (SW fallback'in kaynağı). NS tarafında NS main.c USER CODE 1'de
     yine NVIC temizleniyor, çift güvenlik. */
  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN SysInit */
  /* PORTED FROM FSBL: Dev Boot Mode'da FSBL atlandığı için bu init'leri
     AppliSecure'ın başında yapıyoruz. CubeMX-generated kodu (USER CODE
     dışı) değiştirilmedi. */
  FSBL_PORT_SystemClock_Config();    /* PWR_ExtSupply + PLL1/2 + IC1/2/6/11 */
  FSBL_PORT_MX_GPIO_Init();          /* GPIOA/B/C/E/H clock */
  /* FSBL_PORT_MX_ICACHE_Init() devre dışı: HAL_ICACHE_MODULE_ENABLED
     AppliSecure stm32n6xx_hal_conf.h'de comment'li (FSBL'de aktif).
     ICACHE = CPU I-cache, DMA-write fail ile alakasız (low risk). Eğer
     SystemClock + GPIO ile test fail olursa, hal_conf.h'de macro uncomment
     edip burayı geri açacağız. */
  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPDMA1_Init();
  SystemIsolation_Config();
  /* USER CODE BEGIN 2 */
  /* NS context FPU enable — Secure-only register'lar.
     NSACR.CP10/CP11 SET ETMEDEN sadece NS-CPACR yetmez (NSACR reset 0 →
     NS CPACR write NOCP fault üretir). NS PRIMASK set: NS başladığında
     IRQ disabled state, NS main kendi __enable_irq()'unda açıyor. */
  SCB->NSACR    |= ((1UL << 10) | (1UL << 11));   /* NS can access CP10+CP11 */
  SCB_NS->CPACR |= ((3UL << 20) | (3UL << 22));   /* NS CP10+CP11 full */
  __TZ_set_PRIMASK_NS(1);
  __DSB(); __ISB();

  /* USER CODE END 2 */

  /* Secure SysTick should rather be suspended before calling non-secure  */
  /* in order to avoid wake-up from sleep mode entered by non-secure      */
  /* The Secure SysTick shall be resumed on non-secure callable functions */
  HAL_SuspendTick();

  /*************** Setup and jump to non-secure *******************************/

  NonSecure_Init();

  /* Non-secure software does not return, this code is not executed */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief  Non-secure call function
  *         This function is responsible for Non-secure initialization and switch
  *         to non-secure state
  * @retval None
  */
static void NonSecure_Init(void)
{
  funcptr_NS NonSecure_ResetHandler;

  SCB_NS->VTOR = VTOR_TABLE_NS_START_ADDR;

  /* Set non-secure main stack (MSP_NS) */
  __TZ_set_MSP_NS((*(uint32_t *)VTOR_TABLE_NS_START_ADDR));

  /* Get non-secure reset handler */
  NonSecure_ResetHandler = (funcptr_NS)(*((uint32_t *)((VTOR_TABLE_NS_START_ADDR) + 4U)));

  /* Start non-secure state software application */
  NonSecure_ResetHandler();
}

/**
  * @brief GPDMA1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPDMA1_Init(void)
{

  /* USER CODE BEGIN GPDMA1_Init 0 */

  /* USER CODE END GPDMA1_Init 0 */

  /* Peripheral clock enable */
  __HAL_RCC_GPDMA1_CLK_ENABLE();

  /* USER CODE BEGIN GPDMA1_Init 1 */

  /* USER CODE END GPDMA1_Init 1 */
  /* USER CODE BEGIN GPDMA1_Init 2 */

  /* USER CODE END GPDMA1_Init 2 */

}

/**
  * @brief RIF Initialization Function
  * @param None
  * @retval None
  */
  static void SystemIsolation_Config(void)
{

  /* USER CODE BEGIN RIF_Init 0 */

  /* USER CODE END RIF_Init 0 */

  /* set all required IPs as secure privileged */
  __HAL_RCC_RIFSC_CLK_ENABLE();
  RIMC_MasterConfig_t RIMC_master = {0};
  RIMC_master.MasterCID = RIF_CID_1;
  RIMC_master.SecPriv = RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_PRIV;

  /*RIMC configuration*/
  HAL_RIF_RIMC_ConfigMasterAttributes(RIF_MASTER_INDEX_ETH1, &RIMC_master);

  /*RISUP configuration*/
  /* I2C1 + I2C2 BME280 için NS-erişimli (kullanıcı physical wiring belirsiz — her iki bus tara) */
  HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_I2C1 , RIF_ATTRIBUTE_NSEC | RIF_ATTRIBUTE_NPRIV);
  HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_I2C2 , RIF_ATTRIBUTE_NSEC | RIF_ATTRIBUTE_NPRIV);
  HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_ETH1 , RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_NPRIV);
  HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_ADC12 , RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_NPRIV);
  HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_XSPI2 , RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_NPRIV);
  HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_XSPIM , RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_NPRIV);
  HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_CSI , RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_NPRIV);
  HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_ICACHE , RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_NPRIV);

  /* RISAF Config */
  RISAF_BaseRegionConfig_t risaf_base_config;
  __HAL_RCC_RISAF_CLK_ENABLE();

  /* set up base region configuration for CPUAXI_RAM1*/
  /* region 1 is non-secure */
  risaf_base_config.EndAddress = 0xfffff;
  risaf_base_config.Filtering = RISAF_FILTER_ENABLE;
  risaf_base_config.ReadWhitelist = 255;
  risaf_base_config.WriteWhitelist = 255;
  risaf_base_config.Secure = RIF_ATTRIBUTE_NSEC;
  risaf_base_config.PrivWhitelist = 255;
  risaf_base_config.StartAddress = 0x0000;
  HAL_RIF_RISAF_ConfigBaseRegion(RISAF3, RISAF_REGION_1, &risaf_base_config);

  /* set up base region configuration for CPUAXI_RAM0*/
  /* region 1 is non-secure */
  HAL_RIF_RISAF_ConfigBaseRegion(RISAF2, RISAF_REGION_1, &risaf_base_config);

  /* RIF-Aware IPs Config */

  /* set up GPDMA configuration */

  /* set up GPIO configuration */
  /* GPIOA Non Secure Ports Clock Enable */
  __HAL_RCC_GPIOA_CLK_ENABLE();
  HAL_GPIO_ConfigPinAttributes(GPIOA,GPIO_PIN_3,GPIO_PIN_NSEC|GPIO_PIN_NPRIV);
  HAL_GPIO_ConfigPinAttributes(GPIOA,GPIO_PIN_10,GPIO_PIN_SEC|GPIO_PIN_NPRIV);
  HAL_GPIO_ConfigPinAttributes(GPIOA,GPIO_PIN_11,GPIO_PIN_SEC|GPIO_PIN_NPRIV);
  HAL_GPIO_ConfigPinAttributes(GPIOB,GPIO_PIN_0,GPIO_PIN_SEC|GPIO_PIN_NPRIV);
  HAL_GPIO_ConfigPinAttributes(GPIOB,GPIO_PIN_3,GPIO_PIN_SEC|GPIO_PIN_NPRIV);
  HAL_GPIO_ConfigPinAttributes(GPIOB,GPIO_PIN_6,GPIO_PIN_SEC|GPIO_PIN_NPRIV);
  HAL_GPIO_ConfigPinAttributes(GPIOB,GPIO_PIN_7,GPIO_PIN_SEC|GPIO_PIN_NPRIV);
  HAL_GPIO_ConfigPinAttributes(GPIOB,GPIO_PIN_10,GPIO_PIN_NSEC|GPIO_PIN_NPRIV); /* I2C2_SCL NS */
  HAL_GPIO_ConfigPinAttributes(GPIOB,GPIO_PIN_11,GPIO_PIN_NSEC|GPIO_PIN_NPRIV); /* I2C2_SDA NS */
  HAL_GPIO_ConfigPinAttributes(GPIOC,GPIO_PIN_1,GPIO_PIN_NSEC|GPIO_PIN_NPRIV);  /* I2C1_SDA NS */
  HAL_GPIO_ConfigPinAttributes(GPIOE,GPIO_PIN_3,GPIO_PIN_SEC|GPIO_PIN_NPRIV);
  /* GPIOE Non Secure Ports Clock Enable */
  __HAL_RCC_GPIOE_CLK_ENABLE();
  HAL_GPIO_ConfigPinAttributes(GPIOE,GPIO_PIN_5,GPIO_PIN_NSEC|GPIO_PIN_NPRIV);
  HAL_GPIO_ConfigPinAttributes(GPIOE,GPIO_PIN_6,GPIO_PIN_NSEC|GPIO_PIN_NPRIV);
  /* GPIOG Non Secure Ports Clock Enable */
  __HAL_RCC_GPIOG_CLK_ENABLE();
  HAL_GPIO_ConfigPinAttributes(GPIOG,GPIO_PIN_1,GPIO_PIN_NSEC|GPIO_PIN_NPRIV);
  HAL_GPIO_ConfigPinAttributes(GPIOG,GPIO_PIN_2,GPIO_PIN_NSEC|GPIO_PIN_NPRIV);
  HAL_GPIO_ConfigPinAttributes(GPIOH,GPIO_PIN_9,GPIO_PIN_NSEC|GPIO_PIN_NPRIV); /* I2C1_SCL NS */

  /* USER CODE BEGIN RIF_Init 1 */
  /* I2C1 (PH9/PC1) + I2C2 (PB10/PB11) pin'leri NSEC|NPRIV — NS context'ten
     HAL_I2C_MspInit (AppliNonSecure/Core/Src/stm32n6xx_hal_msp.c) GPIO+AF setup yapacak. */

  /* ============================================================
     NPU peripheral + master RIF setup — KALICI (USER CODE içinde,
     CubeMX regenerate'i bu bloğa dokunmaz).
     Dev Boot Mode'da FSBL atlandığı için NPU peripheral default state'te
     SEC|PRIV kalıyor; CPU NS NPU register yazımı (LL_Arithacc_Init,
     ATON_ARITH_TRANSLATEADDR_SET vb.) silently reject ediliyordu. */

  /* (1) NPU peripheral RIFSC slave attribute → NSEC|NPRIV.
         CPU NS context'ten NPU register write için açar. */
  HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_NPU,
                                         RIF_ATTRIBUTE_NSEC | RIF_ATTRIBUTE_NPRIV);

  /* (2) NPU master RIMC config — ST resmi STM32N6-GettingStarted-Audio
         paterni: MasterCID=RIF_CID_1 (CPU NS ile aynı domain), SEC|PRIV.
         NPU bus master AXISRAM3-6 (npuRAM weights) erişimi için. */
  {
    RIMC_MasterConfig_t npu_master_conf;
    npu_master_conf.MasterCID = RIF_CID_1;
    npu_master_conf.SecPriv   = RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_PRIV;
    HAL_RIF_RIMC_ConfigMasterAttributes(RIF_MASTER_INDEX_NPU, &npu_master_conf);
  }
  /* ============================================================ */

  /* SAI1 → NSEC|NPRIV (CubeMX RISUP list does not include SAI1 by default).
     Bu olmadan NS context'ten SAI register'larına yazım reject edilir;
     mevcut çalışan SAI polling pipeline'ı için ŞART. */
  HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_SAI1,
                                        RIF_ATTRIBUTE_NSEC | RIF_ATTRIBUTE_NPRIV);

  /* ============================================================
     RISAF setup — ST resmi STM32N6-GettingStarted-Audio paterni birebir port.
     ÖNCEKİ HATALAR (düzeltildi):
       - PrivWhitelist = RIF_CID_MASK YANLIŞ → "tüm CID PRIVILEGED ŞART", NPRIV
         transaction'lar (NPU master + CPU NS NPRIV) REDDEDILIYORDU!
       - Tek region (NSEC) YANLIŞ → NPU master default-S transaction'lar RED.
     DOĞRU PATTERN: PrivWhitelist=RIF_CID_NONE + 2 region (Region 0 SEC,
     Region 1 NSEC) tam overlap. ReadWhitelist/WriteWhitelist=MASK (tüm CID R/W).
     N6 RISAF mapping (ST RM):
       RISAF2=AXISRAM1, RISAF3=AXISRAM2, RISAF4=NPU_MST0, RISAF5=NPU_MST1,
       RISAF6=AXISRAM3-6 (TÜM npuRAM!), RISAF7=FLEXMEM, RISAF8=NPU_CACHE. */
  __HAL_RCC_RISAF_CLK_ENABLE();
  {
    struct { RISAF_TypeDef *inst; uint32_t end; } risafs[] = {
      { RISAF2, 0x000FFFFFU },   /* AXISRAM1 (1MB) */
      { RISAF3, 0x000FFFFFU },   /* AXISRAM2 (1MB) */
      { RISAF4, 0xFFFFFFFFU },   /* NPU MST0 (full) */
      { RISAF5, 0xFFFFFFFFU },   /* NPU MST1 (full) */
      { RISAF6, 0xFFFFFFFFU },   /* AXISRAM3-6 npuRAM3-6 (full, KRİTİK!) */
      { RISAF7, 0x0007FFFFU },   /* FLEXMEM (512KB) */
      { RISAF8, 0x0003FFFFU },   /* NPU_CACHE (256KB) */
    };
    RISAF_BaseRegionConfig_t cfg;
    cfg.StartAddress   = 0x00000000U;
    cfg.Filtering      = RISAF_FILTER_ENABLE;
    cfg.PrivWhitelist  = RIF_CID_NONE;   /* NONE = all-NPRIV access allowed */
    cfg.ReadWhitelist  = RIF_CID_MASK;   /* all 8 CIDs can READ */
    cfg.WriteWhitelist = RIF_CID_MASK;   /* all 8 CIDs can WRITE */
    for (uint32_t i = 0; i < sizeof(risafs)/sizeof(risafs[0]); i++) {
      cfg.EndAddress = risafs[i].end;
      /* Region 0 = SEC requests (NPU master default-S geçer) */
      cfg.Secure = RIF_ATTRIBUTE_SEC;
      HAL_RIF_RISAF_ConfigBaseRegion(risafs[i].inst, 0, &cfg);
      /* Region 1 = NSEC requests (CPU NS geçer) */
      cfg.Secure = RIF_ATTRIBUTE_NSEC;
      HAL_RIF_RISAF_ConfigBaseRegion(risafs[i].inst, 1, &cfg);
    }
  }
  /* ============================================================ */
  /* USER CODE END RIF_Init 1 */
  /* USER CODE BEGIN RIF_Init 2 */

  /* USER CODE END RIF_Init 2 */

}

/* USER CODE BEGIN 4 */
/* ============================================================
   PORTED FROM FSBL/Core/Src/main.c
   Hypothesis: Dev Boot Mode bypasses FSBL → these init's missing.
   Test: if NS DMA starts writing after these are added, hypothesis confirmed.
   ============================================================ */

/* PORTED FROM FSBL: SystemClock_Config (line 116-210) */
static void FSBL_PORT_SystemClock_Config(void)
{
  /* Idempotent guard: PLL ve clock zaten target'taysa (bootROM veya FSBL
     önceden setup yapmışsa) bu yeniden init clock glitch yapabilir.
     SystemCoreClock 600 MHz target — eşik 500 MHz ile geçeriz. */
  SystemCoreClockUpdate();
  if (SystemCoreClock >= 500000000U) {
    return;
  }

  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /* Configure the System Power Supply — CRITICAL: external supply mode */
  if (HAL_PWREx_ConfigSupply(PWR_EXTERNAL_SOURCE_SUPPLY) != HAL_OK)
  {
    Error_Handler();
  }

  /* Enable HSI */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSIDiv = RCC_HSI_DIV1;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL1.PLLState = RCC_PLL_NONE;
  RCC_OscInitStruct.PLL2.PLLState = RCC_PLL_NONE;
  RCC_OscInitStruct.PLL3.PLLState = RCC_PLL_NONE;
  RCC_OscInitStruct.PLL4.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /* Switch to intermediate HSI if needed */
  HAL_RCC_GetClockConfig(&RCC_ClkInitStruct);
  if ((RCC_ClkInitStruct.CPUCLKSource == RCC_CPUCLKSOURCE_IC1) ||
     (RCC_ClkInitStruct.SYSCLKSource == RCC_SYSCLKSOURCE_IC2_IC6_IC11))
  {
    RCC_ClkInitStruct.ClockType = (RCC_CLOCKTYPE_CPUCLK | RCC_CLOCKTYPE_SYSCLK);
    RCC_ClkInitStruct.CPUCLKSource = RCC_CPUCLKSOURCE_HSI;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct) != HAL_OK)
    {
      Error_Handler();
    }
  }

  /* PLL1 + PLL2 enable */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_NONE;
  RCC_OscInitStruct.PLL1.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL1.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL1.PLLM = 2;
  RCC_OscInitStruct.PLL1.PLLN = 75;
  RCC_OscInitStruct.PLL1.PLLFractional = 0;
  RCC_OscInitStruct.PLL1.PLLP1 = 1;
  RCC_OscInitStruct.PLL1.PLLP2 = 1;
  RCC_OscInitStruct.PLL2.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL2.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL2.PLLM = 4;
  RCC_OscInitStruct.PLL2.PLLN = 75;
  RCC_OscInitStruct.PLL2.PLLFractional = 0;
  RCC_OscInitStruct.PLL2.PLLP1 = 2;
  RCC_OscInitStruct.PLL2.PLLP2 = 1;
  RCC_OscInitStruct.PLL3.PLLState = RCC_PLL_NONE;
  RCC_OscInitStruct.PLL4.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /* CPU/AHB/APB clocks */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_CPUCLK|RCC_CLOCKTYPE_HCLK
                              |RCC_CLOCKTYPE_SYSCLK|RCC_CLOCKTYPE_PCLK1
                              |RCC_CLOCKTYPE_PCLK2|RCC_CLOCKTYPE_PCLK5
                              |RCC_CLOCKTYPE_PCLK4;
  RCC_ClkInitStruct.CPUCLKSource = RCC_CPUCLKSOURCE_IC1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_IC2_IC6_IC11;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV1;
  RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV1;
  RCC_ClkInitStruct.APB5CLKDivider = RCC_APB5_DIV1;
  RCC_ClkInitStruct.IC1Selection.ClockSelection = RCC_ICCLKSOURCE_PLL2;
  RCC_ClkInitStruct.IC1Selection.ClockDivider = 1;
  RCC_ClkInitStruct.IC2Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
  RCC_ClkInitStruct.IC2Selection.ClockDivider = 6;
  RCC_ClkInitStruct.IC6Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
  RCC_ClkInitStruct.IC6Selection.ClockDivider = 3;
  RCC_ClkInitStruct.IC11Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
  RCC_ClkInitStruct.IC11Selection.ClockDivider = 3;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct) != HAL_OK)
  {
    Error_Handler();
  }
}

/* PORTED FROM FSBL: MX_GPIO_Init (line 325-372) — GPIO clock enable + pin cfg
   Pin'lerin kendisi (I2C vs.) gerek değil ama clock enable'lar SAU/RIF için
   olası önemli olabilir. Minimal port: sadece clock enable'lar. */
static void FSBL_PORT_MX_GPIO_Init(void)
{
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
}

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
