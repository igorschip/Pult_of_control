/**
  ******************************************************************************
  * @file    adc.c
  * @brief   Опрос потенциометров "Скорость" (PA4 / ADC1_IN4) и "Момент"
  *          (PA5 / ADC1_IN5). Соответствие взято из main.h: метка
  *          POTENTIOMETER_SPEED стоит на PA4, POTENTIOMETER_TORQUE - на PA5.
  *
  *  Каналы опрашиваются по очереди: перед каждым преобразованием канал
  *  перенастраивается, запускается одиночное преобразование и АЦП
  *  выключается. Такой вариант медленнее непрерывного сканирования, но
  *  предсказуем и не требует держать АЦП включённым постоянно.
  *
  *  Время выборки взято 55.5 такта: движок потенциометра имеет заметное
  *  сопротивление, при 1.5 тактах (как было в MX_ADC1_Init) отсчёт "плывёт".
  ******************************************************************************
  */

#include "adc.h"

extern ADC_HandleTypeDef hadc1;

static uint16_t s_torque_raw;
static uint16_t s_speed_raw;
static uint8_t  s_fault;
static uint32_t s_last_tick;

/* ------------------------------ Низкий уровень --------------------------- */

/* Одиночное преобразование по каналу. Возвращает 0 и поднимает признак
   неисправности при любой ошибке HAL. */
static uint16_t adc_convert(uint32_t channel)
{
  ADC_ChannelConfTypeDef cfg = {0};
  uint16_t value = 0u;

  cfg.Channel      = channel;
  cfg.Rank         = ADC_REGULAR_RANK_1;
  cfg.SamplingTime = ADC_SAMPLETIME_55CYCLES_5;

  if (HAL_ADC_ConfigChannel(&hadc1, &cfg) != HAL_OK)
  {
    s_fault = 1u;
    return 0u;
  }

  if (HAL_ADC_Start(&hadc1) != HAL_OK)
  {
    s_fault = 1u;
    return 0u;
  }

  if (HAL_ADC_PollForConversion(&hadc1, PANEL_ADC_TIMEOUT_MS) != HAL_OK)
  {
    (void)HAL_ADC_Stop(&hadc1);
    s_fault = 1u;
    return 0u;
  }

  value = (uint16_t)HAL_ADC_GetValue(&hadc1);
  (void)HAL_ADC_Stop(&hadc1);

  return value;
}

/* Сырой отсчёт -> промилле полной шкалы (0..1000). */
static uint16_t adc_to_permille(uint16_t raw)
{
  return (uint16_t)(((uint32_t)raw * 1000u) / 4095u);
}

/* ------------------------------- API ------------------------------------- */

void ADC_Init(void)
{
  ADC_ChannelConfTypeDef cfg = {0};

  s_torque_raw = 0u;
  s_speed_raw  = 0u;
  s_fault      = 0u;
  s_last_tick  = 0u;

  /* Одиночные преобразования по программному запуску, один канал за раз. */
  hadc1.Init.ScanConvMode          = DISABLE;
  hadc1.Init.ContinuousConvMode    = DISABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConv      = ADC_SOFTWARE_START;
  hadc1.Init.DataAlign             = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion       = 1u;

  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    s_fault = 1u;
    return;
  }

  /* Самокалибровка обязательна после включения АЦП. */
  if (HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK)
  {
    s_fault = 1u;
    return;
  }

  cfg.Channel      = ADC_CHANNEL_5;   /* Момент, PA5 */
  cfg.Rank         = ADC_REGULAR_RANK_1;
  cfg.SamplingTime = ADC_SAMPLETIME_55CYCLES_5;

  if (HAL_ADC_ConfigChannel(&hadc1, &cfg) != HAL_OK)
  {
    s_fault = 1u;
  }
}

void ADC_Poll(void)
{
  uint32_t now = HAL_GetTick();

  if ((uint32_t)(now - s_last_tick) < PANEL_ADC_PERIOD_MS)
  {
    return;
  }
  s_last_tick = now;

  s_torque_raw = adc_convert(ADC_CHANNEL_5);   /* Момент, PA5 */
  s_speed_raw  = adc_convert(ADC_CHANNEL_4);   /* Скорость, PA4 */
}

uint16_t ADC_TorqueRaw(void)
{
  return s_torque_raw;
}

uint16_t ADC_SpeedRaw(void)
{
  return s_speed_raw;
}

uint16_t ADC_Torque(void)
{
  return adc_to_permille(s_torque_raw);
}

uint16_t ADC_Speed(void)
{
  return adc_to_permille(s_speed_raw);
}

uint8_t ADC_Fault(void)
{
  return s_fault;
}
