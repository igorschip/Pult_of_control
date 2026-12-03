/**
  ******************************************************************************
  * @file    debug.c
  * @brief   Отладочный вывод в USART2 без использования стандартной библиотеки.
  *
  *  Строка собирается в буфер и уходит одним HAL_UART_Transmit: так меньше
  *  вызовов HAL и предсказуемое время (96 символов на 115200 - около 8 мс).
  *
  *  Побочный эффект: это та же линия, что и Modbus. В режиме логгера
  *  (PANEL_DEBUG_LOG == 1) ответы ведомого не отправляются, иначе текст лога
  *  и кадры перемешаются. Для нормальной работы поставить PANEL_DEBUG_LOG 0.
  ******************************************************************************
  */

#include "debug.h"

#include <stdarg.h>

extern UART_HandleTypeDef huart2;

#define DBG_BUF_SIZE      96u
#define DBG_TX_TIMEOUT_MS 20u

static char     s_buf[DBG_BUF_SIZE];
static uint16_t s_len;

/* ------------------------------ Низкий уровень --------------------------- */

static void dbg_flush(void)
{
  if (s_len == 0u)
  {
    return;
  }

  (void)HAL_UART_Transmit(&huart2, (uint8_t *)s_buf, s_len, DBG_TX_TIMEOUT_MS);
  s_len = 0u;
}

static void dbg_put(char c)
{
  if (s_len >= DBG_BUF_SIZE)
  {
    dbg_flush();
  }

  s_buf[s_len] = c;
  s_len++;
}

static void dbg_str(const char *s)
{
  while (*s != '\0')
  {
    dbg_put(*s);
    s++;
  }
}

/* Число в произвольной системе счисления с выравниванием по ширине. */
static void dbg_uint(uint32_t value, uint32_t base, uint8_t upper,
                     uint8_t width, uint8_t zero_fill)
{
  static const char lo[] = "0123456789abcdef";
  static const char up[] = "0123456789ABCDEF";
  const char *digits = (upper != 0u) ? up : lo;

  char    tmp[11];
  uint8_t n = 0u;
  uint8_t pad;

  if (value == 0u)
  {
    tmp[n] = '0';
    n++;
  }

  while (value != 0u)
  {
    tmp[n] = digits[value % base];
    n++;
    value /= base;
  }

  pad = (width > n) ? (uint8_t)(width - n) : 0u;

  while (pad != 0u)
  {
    dbg_put((zero_fill != 0u) ? '0' : ' ');
    pad--;
  }

  while (n != 0u)
  {
    n--;
    dbg_put(tmp[n]);
  }
}

/* ------------------------------- API ------------------------------------- */

void DEBUG_Printf(const char *fmt, ...)
{
  va_list ap;

  uint32_t    uval;
  int32_t     ival;
  const char *sval;
  uint8_t     zero_fill;
  uint8_t     width;

  va_start(ap, fmt);

  while (*fmt != '\0')
  {
    if (*fmt != '%')
    {
      dbg_put(*fmt);
      fmt++;
      continue;
    }

    fmt++;
    zero_fill = 0u;
    width     = 0u;

    if (*fmt == '0')
    {
      zero_fill = 1u;
      fmt++;
    }

    while ((*fmt >= '0') && (*fmt <= '9'))
    {
      width = (uint8_t)((width * 10u) + (uint8_t)(*fmt - '0'));
      fmt++;
    }

    switch (*fmt)
    {
      case 's':
        sval = va_arg(ap, const char *);
        dbg_str((sval != 0) ? sval : "(null)");
        break;

      case 'c':
        dbg_put((char)va_arg(ap, int));
        break;

      case 'd':
        ival = (int32_t)va_arg(ap, int);
        if (ival < 0)
        {
          dbg_put('-');
          /* Через (ival + 1) - чтобы не переполниться на INT32_MIN. */
          uval = (uint32_t)(-(ival + 1)) + 1u;
        }
        else
        {
          uval = (uint32_t)ival;
        }
        dbg_uint(uval, 10u, 0u, width, zero_fill);
        break;

      case 'u':
        uval = (uint32_t)va_arg(ap, unsigned int);
        dbg_uint(uval, 10u, 0u, width, zero_fill);
        break;

      case 'x':
        uval = (uint32_t)va_arg(ap, unsigned int);
        dbg_uint(uval, 16u, 0u, width, zero_fill);
        break;

      case 'X':
        uval = (uint32_t)va_arg(ap, unsigned int);
        dbg_uint(uval, 16u, 1u, width, zero_fill);
        break;

      case '%':
        dbg_put('%');
        break;

      case '\0':
        /* Строка кончилась сразу после '%' - выходим из цикла. */
        break;

      default:
        /* Неизвестный спецификатор печатаем как есть, без преобразования. */
        dbg_put('%');
        dbg_put(*fmt);
        break;
    }

    if (*fmt != '\0')
    {
      fmt++;
    }
  }

  va_end(ap);
  dbg_flush();
}

void DEBUG_Hex(const char *tag, const uint8_t *data, uint16_t len)
{
  uint16_t i;

  dbg_str(tag);
  dbg_put(':');

  for (i = 0u; i < len; i++)
  {
    dbg_put(' ');
    dbg_uint((uint32_t)data[i], 16u, 1u, 2u, 1u);
  }

  dbg_str("\r\n");
  dbg_flush();
}

void DEBUG_Nop(const char *fmt, ...)
{
  (void)fmt;      /* лог выключен */
}
