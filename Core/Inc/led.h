/**
  ******************************************************************************
  * @file    led.h
  * @brief   Три индикатора панели: "Заряжено", "Готовность", "Работа".
  *
  *  Индикатор "Включено" (VD5) питается постоянно и МК не управляется -
  *  в карте регистров его нет.
  ******************************************************************************
  */

#ifndef PANEL_LED_H
#define PANEL_LED_H

#include "panel_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LED_CHARGED     0u   /* "Заряжено",   зелёный, PA0 */
#define LED_READY       1u   /* "Готовность", зелёный, PA1 */
#define LED_RUN         2u   /* "Работа",     жёлтый,  PB9 */
#define LED_COUNT       3u

#define LED_MASK_CHARGED   0x01u
#define LED_MASK_READY     0x02u
#define LED_MASK_RUN       0x04u
#define LED_MASK_ALL       0x07u

void    LED_Init(void);

/* Задать состояние одного индикатора (0 - погасить, 1 - включить). */
void    LED_Set(uint8_t idx, uint8_t on);
uint8_t LED_Get(uint8_t idx);

/* Задать все три сразу битовой маской LED_MASK_xxx. */
void    LED_SetMask(uint8_t mask);
uint8_t LED_GetMask(void);

/* Мигание: какие индикаторы мигают и с каким периодом (мс).
   Маска 0 - мигание выключено, индикаторы возвращаются к заданному
   регистрами состоянию. */
void    LED_SetBlink(uint8_t mask, uint16_t period_ms);
uint8_t LED_GetBlinkMask(void);

/* Период мигания отдельно: 0 - оставить прежний. */
void    LED_SetBlinkPeriod(uint16_t period_ms);
uint16_t LED_GetBlinkPeriod(void);

/* Периодический вызов из главного цикла: реализует мигание. */
void    LED_Poll(void);

#ifdef __cplusplus
}
#endif

#endif /* PANEL_LED_H */
