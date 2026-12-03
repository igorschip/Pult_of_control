/**
  ******************************************************************************
  * @file    debug.h
  * @brief   Отладочный вывод в UART и дамп кадров.
  *
  *  ВАЖНО: стандартный printf из библиотеки здесь СОЗНАТЕЛЬНО не используется.
  *  В Keil без включённого "Use MicroLIB" printf уходит в полухостинг
  *  (semihosting), получает BKPT и вешает контроллер в HardFault - снаружи это
  *  выглядит как "прошивка не стартует". Поэтому форматирование своё, целиком
  *  на HAL, без libc: работает при любых настройках проекта.
  ******************************************************************************
  */

#ifndef DEBUG_H
#define DEBUG_H

#include "panel_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Свой мини-printf. Поддерживаются: %s %c %d %u %x %X %%
   и выравнивание вида %02X, %03X, %04X, %5u (флаг '0' - нулями). */
void DEBUG_Printf(const char *fmt, ...);

/* Печать буфера в hex: "RX: 0A 03 00 00 00 01 85 71". */
void DEBUG_Hex(const char *tag, const uint8_t *data, uint16_t len);

/* Заглушка на случай выключенного лога: чтобы не плодить #if в вызовах. */
void DEBUG_Nop(const char *fmt, ...);

#if (PANEL_DEBUG_LOG == 1)
  #define DBG                     DEBUG_Printf
  #define DBG_HEX(t, d, n)        DEBUG_Hex((t), (d), (n))
#else
  #define DBG                     DEBUG_Nop
  #define DBG_HEX(t, d, n)        ((void)0)
#endif

#ifdef __cplusplus
}
#endif

#endif /* DEBUG_H */
