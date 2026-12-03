/**
  ******************************************************************************
  * @file    adc.h
  * @brief   Два потенциометра панели: "Момент" (PA4) и "Скорость" (PA5).
  ******************************************************************************
  */

#ifndef PANEL_ADC_H
#define PANEL_ADC_H

#include "panel_config.h"

#ifdef __cplusplus
extern "C" {
#endif

void     ADC_Init(void);
void     ADC_Poll(void);

/* Сырые отсчёты 0..4095. */
uint16_t ADC_TorqueRaw(void);
uint16_t ADC_SpeedRaw(void);

/* Приведённые значения 0..1000 (промилле от полной шкалы). */
uint16_t ADC_Torque(void);
uint16_t ADC_Speed(void);

/* 1 - АЦП не отвечает (последняя попытка преобразования не удалась). */
uint8_t  ADC_Fault(void);

#ifdef __cplusplus
}
#endif

#endif /* PANEL_ADC_H */
