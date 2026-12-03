/**
  ******************************************************************************
  * @file    led.c
  * @brief   Управление светодиодными индикаторами панели.
  *
  *  Каждый светодиод сидит на затворе N-канального MOSFET, поэтому
  *  логическая единица на выводе = индикатор горит.
  ******************************************************************************
  */

#include "led.h"

/* --------------------------- Карта выводов ------------------------------- */

typedef struct
{
  GPIO_TypeDef *port;
  uint16_t      pin;
} led_pin_t;

static const led_pin_t s_led[LED_COUNT] =
{
  { CHARGED_LED_GPIO_Port, CHARGED_LED_Pin },   /* "Заряжено"   */
  { READY_LED_GPIO_Port,   READY_LED_Pin   },   /* "Готовность" */
  { WORKING_LED_GPIO_Port, WORKING_LED_Pin }    /* "Работа"     */
};

/* ------------------------------- Состояние ------------------------------- */

static uint8_t  s_mask;          /* заданное состояние индикаторов      */
static uint8_t  s_applied;       /* реально выданное на выводы          */
static uint8_t  s_blink_mask;    /* какие индикаторы мигают             */
static uint16_t s_blink_ms;      /* период мигания, мс                  */

/* ------------------------------ Низкий уровень --------------------------- */

static void led_write(uint8_t idx, uint8_t on)
{
#if (PANEL_LED_ACTIVE_HIGH == 1)
  GPIO_PinState level = (on != 0u) ? GPIO_PIN_SET : GPIO_PIN_RESET;
#else
  GPIO_PinState level = (on != 0u) ? GPIO_PIN_RESET : GPIO_PIN_SET;
#endif

  HAL_GPIO_WritePin(s_led[idx].port, s_led[idx].pin, level);
}

static void led_apply(uint8_t mask)
{
  uint8_t i;

  for (i = 0u; i < LED_COUNT; i++)
  {
    led_write(i, (uint8_t)((mask >> i) & 1u));
  }

  s_applied = mask;
}

/* ------------------------------- API ------------------------------------- */

void LED_Init(void)
{
  s_mask       = 0u;
  s_applied    = 0xFFu;   /* заведомо не совпадает - заставит обновить выводы */
  s_blink_mask = 0u;
  s_blink_ms   = PANEL_LED_BLINK_MS_DEF;

  led_apply(0u);
}

void LED_Set(uint8_t idx, uint8_t on)
{
  if (idx >= LED_COUNT)
  {
    return;
  }

  if (on != 0u)
  {
    s_mask = (uint8_t)(s_mask | (uint8_t)(1u << idx));
  }
  else
  {
    s_mask = (uint8_t)(s_mask & (uint8_t)~(1u << idx));
  }
}

uint8_t LED_Get(uint8_t idx)
{
  if (idx >= LED_COUNT)
  {
    return 0u;
  }

  return (uint8_t)((s_mask >> idx) & 1u);
}

void LED_SetMask(uint8_t mask)
{
  s_mask = (uint8_t)(mask & LED_MASK_ALL);
}

uint8_t LED_GetMask(void)
{
  return s_mask;
}

void LED_SetBlink(uint8_t mask, uint16_t period_ms)
{
  s_blink_mask = (uint8_t)(mask & LED_MASK_ALL);

  if (period_ms != 0u)
  {
    s_blink_ms = period_ms;
  }
}

uint8_t LED_GetBlinkMask(void)
{
  return s_blink_mask;
}

void LED_SetBlinkPeriod(uint16_t period_ms)
{
  if (period_ms != 0u)
  {
    s_blink_ms = period_ms;
  }
}

uint16_t LED_GetBlinkPeriod(void)
{
  return s_blink_ms;
}

void LED_Poll(void)
{
  uint8_t  out = s_mask;
  uint32_t half;

  if ((s_blink_mask != 0u) && (s_blink_ms != 0u))
  {
    half = (uint32_t)s_blink_ms / 2u;

    if (half == 0u)
    {
      half = 1u;
    }

    /* Мигающая часть "перекрывает" постоянное состояние: индикатор,
       отданный в мигание, горит только в нечётной половине периода. */
    if (((HAL_GetTick() / half) & 1u) != 0u)
    {
      out = (uint8_t)((s_mask & (uint8_t)~s_blink_mask) | s_blink_mask);
    }
    else
    {
      out = (uint8_t)(s_mask & (uint8_t)~s_blink_mask);
    }
  }

  if (out != s_applied)
  {
    led_apply(out);
  }
}
