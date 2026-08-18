/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    gpio.h
  * @brief   This file contains all the function prototypes for
  *          the gpio.c file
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
/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __GPIO_H__
#define __GPIO_H__

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* USER CODE BEGIN Private defines */

enum
{
  POWER_FATAL_NONE = 0U,
  POWER_FATAL_ERROR_HANDLER = 1U,
  POWER_FATAL_NMI = 2U,
  POWER_FATAL_HARDFAULT = 3U,
  POWER_FATAL_MEMMANAGE = 4U,
  POWER_FATAL_BUSFAULT = 5U,
  POWER_FATAL_USAGEFAULT = 6U,
  POWER_FATAL_STACK_OVERFLOW = 7U,
  POWER_FATAL_MALLOC_FAILED = 8U,
  POWER_FATAL_ASSERT = 9U,
  POWER_FATAL_LVGL_ASSERT = 10U
};

/* USER CODE END Private defines */

void MX_GPIO_Init(void);

/* USER CODE BEGIN Prototypes */

extern volatile uint32_t g_power_fatal_reason;
extern volatile uint32_t g_power_fatal_cfsr;
extern volatile uint32_t g_power_fatal_hfsr;
extern volatile uint32_t g_power_fatal_bfar;
extern volatile uint32_t g_power_fatal_mmfar;

void power_output_emergency_off(uint32_t reason);

/* USER CODE END Prototypes */

#ifdef __cplusplus
}
#endif
#endif /*__ GPIO_H__ */

