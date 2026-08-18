/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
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
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32h7xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define LCD_RST_Pin GPIO_PIN_2
#define LCD_RST_GPIO_Port GPIOB
#define ADS1220_CS_Pin GPIO_PIN_12
#define ADS1220_CS_GPIO_Port GPIOB
#define CV_CC_STATUS_Pin GPIO_PIN_10
#define CV_CC_STATUS_GPIO_Port GPIOC
#define POWER_EN_Pin GPIO_PIN_11
#define POWER_EN_GPIO_Port GPIOC
#define CTP_SDA_Pin GPIO_PIN_11
#define CTP_SDA_GPIO_Port GPIOD
#define CTP_SCL_Pin GPIO_PIN_12
#define CTP_SCL_GPIO_Port GPIOD
#define CTP_INT_Pin GPIO_PIN_13
#define CTP_INT_GPIO_Port GPIOD
#define CTP_RST_Pin GPIO_PIN_3
#define CTP_RST_GPIO_Port GPIOG
#define LCD_BL_Pin GPIO_PIN_14
#define LCD_BL_GPIO_Port GPIOG

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
