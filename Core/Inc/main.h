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
#include "stm32f1xx_hal.h"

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
#define CHARGED_LED_Pin GPIO_PIN_0
#define CHARGED_LED_GPIO_Port GPIOA
#define READY_LED_Pin GPIO_PIN_1
#define READY_LED_GPIO_Port GPIOA
#define POTENTIOMETER_SPEED_Pin GPIO_PIN_4
#define POTENTIOMETER_SPEED_GPIO_Port GPIOA
#define POTENTIOMETER_TORQUE_Pin GPIO_PIN_5
#define POTENTIOMETER_TORQUE_GPIO_Port GPIOA
#define KEYPAD_LIN1_Pin GPIO_PIN_0
#define KEYPAD_LIN1_GPIO_Port GPIOB
#define KEYPAD_LIN2_Pin GPIO_PIN_1
#define KEYPAD_LIN2_GPIO_Port GPIOB
#define KEYPAD_LIN3_Pin GPIO_PIN_2
#define KEYPAD_LIN3_GPIO_Port GPIOB
#define LCD_RS_PIN_Pin GPIO_PIN_12
#define LCD_RS_PIN_GPIO_Port GPIOB
#define LCD_E_PIN_Pin GPIO_PIN_13
#define LCD_E_PIN_GPIO_Port GPIOB
#define LCD_D4_PIN_Pin GPIO_PIN_14
#define LCD_D4_PIN_GPIO_Port GPIOB
#define LCD_D5_PIN_Pin GPIO_PIN_15
#define LCD_D5_PIN_GPIO_Port GPIOB
#define LCD_D7_PIN_Pin GPIO_PIN_8
#define LCD_D7_PIN_GPIO_Port GPIOA
#define LCD_D6_PIN_Pin GPIO_PIN_9
#define LCD_D6_PIN_GPIO_Port GPIOA
#define KEYPAD_COL1_Pin GPIO_PIN_6
#define KEYPAD_COL1_GPIO_Port GPIOB
#define KEYPAD_COL2_Pin GPIO_PIN_7
#define KEYPAD_COL2_GPIO_Port GPIOB
#define KEYPAD_COL3_Pin GPIO_PIN_8
#define KEYPAD_COL3_GPIO_Port GPIOB
#define WORKING_LED_Pin GPIO_PIN_9
#define WORKING_LED_GPIO_Port GPIOB

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
