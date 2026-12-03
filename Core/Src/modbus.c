/**
  ******************************************************************************
  * @file    modbus.c
  * @brief   Modbus RTU, ведомое устройство. Поддерживаемые функции:
  *            0x03 - чтение регистров хранения
  *            0x04 - чтение входных регистров (та же карта, см. regs.c)
  *            0x06 - запись одного регистра
  *            0x10 - запись нескольких регистров
  *
  *  Обмен идёт по трёхпроводной линии UART (GND, RX, TX) без приёмопередатчика
  *  RS-485, поэтому управление направлением не требуется.
  *
  *  Кадр считается принятым, когда после последнего байта прошло t3.5.
  *  При 115200 бод это 1750 мкс по спецификации; здесь используется
  *  округление до 2 мс по системному таймеру.
  ******************************************************************************
  */

#include "modbus.h"
#include "regs.h"
#include "debug.h"

#include <string.h>

extern UART_HandleTypeDef huart2;

/* ------------------------------- Буферы ---------------------------------- */

/* s_rx_byte меняет только прерывание, поэтому volatile ему не нужен;
   а s_rx_len читает главный цикл - без volatile компилятор вправе
   закэшировать его значение и "не увидеть" приход кадра. */
static uint8_t  s_rx_byte;                       /* байт для HAL_UART_Receive_IT */
static uint8_t  s_rx[PANEL_MB_RX_MAX];
static volatile uint16_t s_rx_len;
static volatile uint32_t s_rx_tick;              /* метка последнего байта       */

static uint8_t  s_frame[PANEL_MB_RX_MAX];         /* копия принятого кадра        */
static uint8_t  s_tx[PANEL_MB_TX_MAX];

static uint8_t  s_broadcast;                     /* кадр адресован всем: не отвечаем */

/* Счётчики для диагностики линии: видны в регистрах 0x0052 и 0x0053. */
static volatile uint16_t s_rx_bytes;             /* принято байт всего           */
static volatile uint16_t s_frames_ok;            /* принято корректных кадров    */

#if (PANEL_DEBUG_UART_ECHO == 1)
static volatile uint8_t s_echo_byte;
static volatile uint8_t s_echo_pending;
#endif

/* ------------------------------ CRC16 Modbus ----------------------------- */

static uint16_t mb_crc16(const uint8_t *data, uint16_t len)
{
  uint16_t crc = 0xFFFFu;
  uint8_t  bit;

  while (len-- != 0u)
  {
    crc ^= (uint16_t)(*data++);

    for (bit = 0u; bit < 8u; bit++)
    {
      if ((crc & 0x0001u) != 0u)
      {
        crc = (uint16_t)((crc >> 1) ^ 0xA001u);
      }
      else
      {
        crc = (uint16_t)(crc >> 1);
      }
    }
  }

  return crc;
}

/* ------------------------------ Отправка --------------------------------- */

/* Дописывает CRC и отдаёт кадр в UART. Ответ на широковещательный запрос
   не формируется (по протоколу ведомые на адрес 0 не отвечают). */
static void mb_send(uint16_t len)
{
  uint16_t crc;

  if (s_broadcast != 0u)
  {
    return;
  }

  crc = mb_crc16(s_tx, len);
  s_tx[len]      = (uint8_t)(crc & 0x00FFu);
  s_tx[len + 1u] = (uint8_t)(crc >> 8);
  len = (uint16_t)(len + 2u);

#if (PANEL_DEBUG_LOG == 1)
  /* Режим логгера: ответ не отправляем, только показываем,
     что ушло бы в линию. */
  DBG_HEX("TX", s_tx, len);
#else
  (void)HAL_UART_Transmit(&huart2, s_tx, len, PANEL_MB_TX_TIMEOUT_MS);
#endif
}

static void mb_exception(uint8_t fc, uint8_t code)
{
  s_tx[0] = PANEL_MB_ADDRESS;
  s_tx[1] = (uint8_t)(fc | 0x80u);
  s_tx[2] = code;

  mb_send(3u);
}

/* ------------------------------ Обработчики ------------------------------ */

/* FC 0x03 / 0x04. Возвращает 0, если ответ уже отправлен, иначе код
   исключения. */
static uint8_t mb_read(const uint8_t *frm, uint16_t len, uint8_t fc)
{
  uint16_t start;
  uint16_t qty;
  uint16_t i;
  uint16_t value;

  if (len != 8u)
  {
    return 0x03u;                       /* неверная длина кадра */
  }

  start = (uint16_t)(((uint16_t)frm[2] << 8) | frm[3]);
  qty   = (uint16_t)(((uint16_t)frm[4] << 8) | frm[5]);

  if ((qty == 0u) || (qty > PANEL_MB_MAX_READ_REGS))
  {
    return 0x03u;
  }

  if ((uint32_t)qty * 2u + 3u > (uint32_t)PANEL_MB_TX_MAX)
  {
    return 0x03u;
  }

  /* Сначала проверяем весь диапазон: частичный ответ недопустим. */
  for (i = 0u; i < qty; i++)
  {
    if (REGS_IsReadable((uint16_t)(start + i)) == 0u)
    {
      return 0x02u;
    }
  }

  s_tx[0] = PANEL_MB_ADDRESS;
  s_tx[1] = fc;
  s_tx[2] = (uint8_t)(qty * 2u);

  for (i = 0u; i < qty; i++)
  {
    value = REGS_ReadValue((uint16_t)(start + i));
    s_tx[3u + i * 2u] = (uint8_t)(value >> 8);
    s_tx[4u + i * 2u] = (uint8_t)(value & 0x00FFu);
  }

  mb_send((uint16_t)(3u + qty * 2u));
  return 0u;
}

/* FC 0x06. */
static uint8_t mb_write_one(const uint8_t *frm, uint16_t len)
{
  uint16_t addr;
  uint16_t value;
  uint8_t  rc;

  if (len != 8u)
  {
    return 0x03u;
  }

  addr  = (uint16_t)(((uint16_t)frm[2] << 8) | frm[3]);
  value = (uint16_t)(((uint16_t)frm[4] << 8) | frm[5]);

  if (REGS_IsWritable(addr) == 0u)
  {
    return 0x02u;
  }

  rc = REGS_WriteValue(addr, value);

  if (rc != 0u)
  {
    REGS_AddReject();
    return rc;
  }

  /* По протоколу ответ на 0x06 - эхо запроса. */
  memcpy(s_tx, frm, 6u);
  mb_send(6u);

  return 0u;
}

/* FC 0x10. */
static uint8_t mb_write_many(const uint8_t *frm, uint16_t len)
{
  uint16_t start;
  uint16_t qty;
  uint16_t bytes;
  uint16_t i;
  uint8_t  rc;

  if (len < 9u)
  {
    return 0x03u;
  }

  start = (uint16_t)(((uint16_t)frm[2] << 8) | frm[3]);
  qty   = (uint16_t)(((uint16_t)frm[4] << 8) | frm[5]);
  bytes = (uint16_t)frm[6];

  if ((qty == 0u) || (qty > PANEL_MB_MAX_WRITE_REGS))
  {
    return 0x03u;
  }

  if ((bytes != (uint16_t)(qty * 2u)) || (len != (uint16_t)(9u + bytes)))
  {
    return 0x03u;
  }

  if (start == REG_LCD_STR)
  {
    /* Вывод строки символов от текущего курсора - отдельный "псевдорегион",
       у него своя семантика, поэтому он обрабатывается до общей проверки. */
    if (qty > PANEL_LCD_COLS)
    {
      return 0x03u;
    }

    REGS_WriteString(&frm[7], qty);
  }
  else
  {
    for (i = 0u; i < qty; i++)
    {
      if (REGS_IsWritable((uint16_t)(start + i)) == 0u)
      {
        return 0x02u;
      }
    }

    for (i = 0u; i < qty; i++)
    {
      uint16_t value = (uint16_t)(((uint16_t)frm[7u + i * 2u] << 8) | frm[8u + i * 2u]);

      rc = REGS_WriteValue((uint16_t)(start + i), value);

      if (rc != 0u)
      {
        REGS_AddReject();
        return rc;
      }
    }
  }

  s_tx[0] = PANEL_MB_ADDRESS;
  s_tx[1] = frm[1];
  s_tx[2] = frm[2];
  s_tx[3] = frm[3];
  s_tx[4] = frm[4];
  s_tx[5] = frm[5];

  mb_send(6u);
  return 0u;
}

/* --------------------------- Разбор кадра -------------------------------- */

static void mb_process(const uint8_t *frm, uint16_t len)
{
  uint16_t crc_calc;
  uint16_t crc_rx;
  uint8_t  addr;
  uint8_t  fc;
  uint8_t  exc;

  if (len < 4u)
  {
    REGS_AddFrameError();
    return;
  }

  addr = frm[0];

  /* Чужой адрес - молчим, это не ошибка. */
  if ((addr != PANEL_MB_ADDRESS) && (addr != 0u))
  {
    DBG("  skip: addr=0x%02X, our=0x%02X\r\n",
        (unsigned int)addr, (unsigned int)PANEL_MB_ADDRESS);
    return;
  }

  crc_rx   = (uint16_t)((uint16_t)frm[len - 2u] | ((uint16_t)frm[len - 1u] << 8));
  crc_calc = mb_crc16(frm, (uint16_t)(len - 2u));

  if (crc_rx != crc_calc)
  {
    DBG("  CRC bad: in=0x%04X calc=0x%04X len=%u\r\n",
        (unsigned int)crc_rx, (unsigned int)crc_calc, (unsigned int)len);
    REGS_AddFrameError();
    return;
  }

  s_broadcast = (addr == 0u) ? 1u : 0u;
  REGS_NoteRequest();

  if (s_frames_ok < 0xFFFFu)
  {
    s_frames_ok++;
  }

  fc = frm[1];

  switch (fc)
  {
    case 0x03u:
    case 0x04u:
      exc = mb_read(frm, len, fc);
      break;

    case 0x06u:
      exc = mb_write_one(frm, len);
      break;

    case 0x10u:
      exc = mb_write_many(frm, len);
      break;

    default:
      exc = 0x01u;                      /* функция не поддерживается */
      break;
  }

  if (exc != 0u)
  {
    mb_exception(fc, exc);
  }

  s_broadcast = 0u;
}

/* --------------------------------- API ----------------------------------- */

void MODBUS_Init(void)
{
  s_rx_len    = 0u;
  s_broadcast = 0u;
  s_rx_tick   = HAL_GetTick();
  s_rx_bytes  = 0u;
  s_frames_ok = 0u;
#if (PANEL_DEBUG_UART_ECHO == 1)
  s_echo_pending = 0u;
#endif

#if (PANEL_USART_IRQ_IN_MODBUS == 1)
  /* Прерывание USART2 разрешаем здесь, чтобы модуль не зависел от настроек
     CubeMX и от содержимого stm32f1xx_it.c (в исходном проекте обработчика
     USART2_IRQHandler нет). Приоритет 1 - выше главного цикла, ниже
     системных исключений. */
  HAL_NVIC_SetPriority(USART2_IRQn, 1u, 0u);
  HAL_NVIC_EnableIRQ(USART2_IRQn);
#endif

  (void)HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1u);
}

void MODBUS_Poll(void)
{
  uint16_t len;

#if (PANEL_DEBUG_UART_ECHO == 1)
  /* Режим эха: возвращаем каждый принятый байт и Modbus не разбираем. */
  if (s_echo_pending != 0u)
  {
    uint8_t b = s_echo_byte;

    s_echo_pending = 0u;
    (void)HAL_UART_Transmit(&huart2, &b, 1u, PANEL_MB_TX_TIMEOUT_MS);
  }
  return;
#else
  if (s_rx_len == 0u)
  {
    return;
  }

  /* Ждём тишину длиной t3.5 - значит, кадр закончился. */
  if ((uint32_t)(HAL_GetTick() - s_rx_tick) < PANEL_MB_T35_MS)
  {
    return;
  }

  /* Кадр забираем под коротким запретом прерываний: иначе следующий
     байт от мастера может испортить копию. */
  __disable_irq();
  len      = s_rx_len;
  s_rx_len = 0u;
  memcpy(s_frame, s_rx, len);
  __enable_irq();

  DBG_HEX("RX", s_frame, len);

  mb_process(s_frame, len);
#endif
}

uint16_t MODBUS_RxBytes(void)
{
  return s_rx_bytes;
}

uint16_t MODBUS_FramesOk(void)
{
  return s_frames_ok;
}

/* ------------------------- Обратные вызовы HAL --------------------------- */

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  uint8_t b;

  if (huart->Instance == USART2)
  {
    /* Сохраняем принятый байт до перезапуска приёма: HAL пишет следующий
       байт в тот же s_rx_byte. */
    b = s_rx_byte;

    if (s_rx_bytes < 0xFFFFu)
    {
      s_rx_bytes++;
    }

#if (PANEL_DEBUG_UART_ECHO == 1)
    /* Режим эха: байт откладываем, отправлять будет главный цикл -
       в прерывании ждать окончания передачи нельзя. */
    s_echo_byte    = b;
    s_echo_pending = 1u;
#else
    if (s_rx_len < PANEL_MB_RX_MAX)
    {
      s_rx[s_rx_len] = b;
      s_rx_len++;
    }
    else
    {
      /* Кадр длиннее буфера - гарантированно мусор. */
      s_rx_len = 0u;
      REGS_AddFrameError();
    }
#endif

    s_rx_tick = HAL_GetTick();

    (void)HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1u);
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART2)
  {
    s_rx_len = 0u;
    REGS_AddFrameError();

    /* После переполнения или ошибки приём нужно запустить заново. */
    (void)HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1u);
  }
}

#if (PANEL_USART_IRQ_IN_MODBUS == 1)
/* Обработчик прерывания USART2. Обычно его генерирует CubeMX в
   stm32f1xx_it.c; здесь он нужен потому, что в проекте этот обработчик
   отсутствует, а приём работает по прерываниям.
   Если включите "USART2 global interrupt" в CubeMX - поставьте
   PANEL_USART_IRQ_IN_MODBUS 0, иначе линковщик выдаст дубликат символа. */
void USART2_IRQHandler(void)
{
  HAL_UART_IRQHandler(&huart2);
}
#endif
