/**
  ******************************************************************************
  * @file    regs.c
  * @brief   Карта регистров: связка адресного пространства Modbus с периферией.
  *
  *  Здесь нет ни разбора кадров, ни работы с UART - только "что лежит по
  *  какому адресу" и проверка допустимости обращения. Транспорт находится
  *  в modbus.c, поэтому карту можно менять, не трогая протокол.
  ******************************************************************************
  */

#include "regs.h"
#include "lcd.h"
#include "keypad.h"
#include "led.h"
#include "adc.h"
#include "modbus.h"

#include <string.h>

/* ------------------------------- Состояние ------------------------------- */

/* Зеркало экрана в CP1251: то, что записал мастер. Нужно, чтобы:
   - отдавать обратно ровно то, что записали (обратное преобразование
     "код дисплея -> CP1251" неоднозначно, например для Ё);
   - мастер мог прочитать экран целиком одним запросом. */
static uint8_t  s_screen[PANEL_LCD_SIZE];

static uint8_t  s_row;              /* курсор: строка                       */
static uint8_t  s_col;              /* курсор: столбец                      */
static uint8_t  s_selftest;         /* 0 - идёт, 1 - норма, 2 - ошибка      */
static uint16_t s_err_frame;        /* счётчик ошибок кадра                 */
static uint16_t s_err_reject;       /* счётчик отклонённых записей          */
static uint16_t s_flags;            /* "залипшие" биты состояния            */
static uint16_t s_comm_timeout;     /* таймаут контроля связи, мс           */
static uint32_t s_last_request;     /* метка последнего корректного запроса */

/* ------------------------------ Вспомогательное -------------------------- */

static uint8_t regs_link_lost(void)
{
  if (s_comm_timeout == 0u)
  {
    return 0u;
  }

  return ((uint32_t)(HAL_GetTick() - s_last_request) > (uint32_t)s_comm_timeout) ? 1u : 0u;
}

static uint16_t regs_status(void)
{
  uint16_t st = s_flags;

  if (KEYPAD_StuckMask() != 0u)
  {
    st |= ST_KEY_STUCK_BOOT;
  }
  else if (KEYPAD_Fault() != 0u)
  {
    st |= ST_KEY_STUCK_RUN;
  }

  if (ADC_Fault() != 0u)
  {
    st |= ST_ADC_FAULT;
  }

  if (regs_link_lost() != 0u)
  {
    st |= ST_LINK_LOST;
  }

  return st;
}

/* Запись символа от курсора с переходом на следующую строку.
   Экран рассматривается как одна лента из 80 знакомест. */
static void regs_put_char(uint8_t ch)
{
  uint16_t idx = (uint16_t)s_row * PANEL_LCD_COLS + s_col;

  s_screen[idx] = ch;
  LCD_SetCharCp(s_row, s_col, ch);

  s_col++;
  if (s_col >= PANEL_LCD_COLS)
  {
    s_col = 0u;
    s_row++;
    if (s_row >= PANEL_LCD_ROWS)
    {
      s_row = 0u;
    }
  }
}

static uint8_t regs_lcd_cmd(uint16_t cmd)
{
  switch (cmd)
  {
    case LCD_CMD_CLEAR:
      LCD_Clear();
      memset(s_screen, 0x20, sizeof(s_screen));
      s_row = 0u;
      s_col = 0u;
      break;

    case LCD_CMD_HOME:
      LCD_Home();
      s_row = 0u;
      s_col = 0u;
      break;

    case LCD_CMD_ON:
      LCD_Display(1u);
      break;

    case LCD_CMD_OFF:
      LCD_Display(0u);
      break;

    case LCD_CMD_SHIFT_LEFT:
      LCD_Shift(-1);
      break;

    case LCD_CMD_SHIFT_RIGHT:
      LCD_Shift(1);
      break;

    default:
      return 0x03u;   /* недопустимое значение */
  }

  return 0u;
}

/* ------------------------------- API ------------------------------------- */

void REGS_Init(void)
{
  uint16_t i;

  for (i = 0u; i < PANEL_LCD_SIZE; i++)
  {
    s_screen[i] = 0x20u;
  }

  s_row          = 0u;
  s_col          = 0u;
  s_selftest     = 0u;
  s_err_frame    = 0u;
  s_err_reject   = 0u;
  s_flags        = 0u;
  s_comm_timeout = 0u;
  s_last_request = HAL_GetTick();
}

void REGS_Poll(void)
{
  /* Единственное место, где содержимое экранного буфера уходит в модуль:
     за один проход главного цикла все изменения кадра выводятся разом. */
  LCD_Redraw();
}

uint8_t REGS_IsReadable(uint16_t addr)
{
  if (addr <= REG_ERR_REJECT)                                   { return 1u; }  /* 0x0000..0x0008 */
  if ((addr >= REG_KEY_CODE) && (addr <= REG_KEY_HOLD))          { return 1u; }
  if ((addr >= REG_LED_CHARGED) && (addr <= REG_LED_BLINK_MS))   { return 1u; }
  if ((addr == REG_LCD_ROW) || (addr == REG_LCD_COL) ||
      (addr == REG_LCD_CHAR))                                    { return 1u; }
  if ((addr >= REG_ADC_TORQUE) && (addr <= REG_ADC_SPEED_RAW))   { return 1u; }
  if ((addr == REG_COMM_TIMEOUT) || (addr == REG_LINK_STATE))    { return 1u; }
  if ((addr == REG_UART_RX_BYTES) || (addr == REG_MB_FRAMES_OK)) { return 1u; }
  if ((addr >= REG_SCREEN) && (addr < (REG_SCREEN + PANEL_LCD_SIZE))) { return 1u; }

  return 0u;
}

uint8_t REGS_IsWritable(uint16_t addr)
{
  if (addr == REG_CMD)                                           { return 1u; }
  if ((addr >= REG_LED_CHARGED) && (addr <= REG_LED_BLINK_MS))    { return 1u; }
  if ((addr == REG_LCD_ROW) || (addr == REG_LCD_COL) ||
      (addr == REG_LCD_CHAR) || (addr == REG_LCD_CMD))            { return 1u; }
  if (addr == REG_COMM_TIMEOUT)                                   { return 1u; }
  if ((addr >= REG_SCREEN) && (addr < (REG_SCREEN + PANEL_LCD_SIZE))) { return 1u; }

  return 0u;
}

uint16_t REGS_ReadValue(uint16_t addr)
{
  if ((addr >= REG_SCREEN) && (addr < (REG_SCREEN + PANEL_LCD_SIZE)))
  {
    return (uint16_t)s_screen[addr - REG_SCREEN];
  }

  switch (addr)
  {
    case REG_STATUS:         return regs_status();
    case REG_DEV_TYPE:       return 0x0001u;
    case REG_FW_VERSION:     return PANEL_FW_VERSION;
    case REG_PROTO_VERSION:  return PANEL_PROTO_VERSION;
    case REG_SELFTEST:       return (uint16_t)s_selftest;
    case REG_UPTIME_S:       return (uint16_t)(HAL_GetTick() / 1000u);
    case REG_UPTIME_M:       return (uint16_t)(HAL_GetTick() / 60000u);
    case REG_ERR_FRAME:      return s_err_frame;
    case REG_ERR_REJECT:     return s_err_reject;

    case REG_KEY_CODE:       return (uint16_t)KEYPAD_Code();
    case REG_KEY_EVENT:      return KEYPAD_EventCount();
    case REG_KEY_MASK:       return KEYPAD_Mask();
    case REG_KEY_STUCK:      return KEYPAD_StuckMask();
    case REG_KEY_HOLD:       return (uint16_t)(KEYPAD_HoldMs() / 10u);

    case REG_LED_CHARGED:    return (uint16_t)LED_Get(LED_CHARGED);
    case REG_LED_READY:      return (uint16_t)LED_Get(LED_READY);
    case REG_LED_RUN:        return (uint16_t)LED_Get(LED_RUN);
    case REG_LED_MASK:       return (uint16_t)LED_GetMask();
    case REG_LED_BLINK_MASK: return (uint16_t)LED_GetBlinkMask();
    case REG_LED_BLINK_MS:   return LED_GetBlinkPeriod();

    case REG_LCD_ROW:        return (uint16_t)s_row;
    case REG_LCD_COL:        return (uint16_t)s_col;
    case REG_LCD_CHAR:       return (uint16_t)s_screen[(uint16_t)s_row * PANEL_LCD_COLS + s_col];

    case REG_ADC_TORQUE:     return ADC_Torque();
    case REG_ADC_SPEED:      return ADC_Speed();
    case REG_ADC_TORQUE_RAW: return ADC_TorqueRaw();
    case REG_ADC_SPEED_RAW:  return ADC_SpeedRaw();

    case REG_COMM_TIMEOUT:   return s_comm_timeout;
    case REG_LINK_STATE:     return (uint16_t)regs_link_lost();
    case REG_UART_RX_BYTES:  return MODBUS_RxBytes();
    case REG_MB_FRAMES_OK:   return MODBUS_FramesOk();

    default:                 return 0u;
  }
}

uint8_t REGS_WriteValue(uint16_t addr, uint16_t value)
{
  uint8_t byte = (uint8_t)(value & 0x00FFu);

  /* Экран целиком: обычная запись по одному символу, в том числе
     блочная запись 80 регистров одной командой FC 0x10. */
  if ((addr >= REG_SCREEN) && (addr < (REG_SCREEN + PANEL_LCD_SIZE)))
  {
    uint16_t idx = (uint16_t)(addr - REG_SCREEN);

    s_screen[idx] = byte;
    LCD_SetCharCp((uint8_t)(idx / PANEL_LCD_COLS), (uint8_t)(idx % PANEL_LCD_COLS), byte);
    return 0u;
  }

  switch (addr)
  {
    case REG_CMD:
      if (value == CMD_CLEAR_ERRORS)
      {
        s_flags      = 0u;
        s_err_frame  = 0u;
        s_err_reject = 0u;
        return 0u;
      }
      if (value == CMD_RESET)
      {
        HAL_NVIC_SystemReset();
        return 0u;
      }
      return 0x03u;

    case REG_LED_CHARGED:
    case REG_LED_READY:
    case REG_LED_RUN:
      if (value > 1u)
      {
        return 0x03u;
      }
      LED_Set((uint8_t)(addr - REG_LED_CHARGED), byte);
      return 0u;

    case REG_LED_MASK:
      if (value > LED_MASK_ALL)
      {
        return 0x03u;
      }
      LED_SetMask(byte);
      return 0u;

    case REG_LED_BLINK_MASK:
      if (value > LED_MASK_ALL)
      {
        return 0x03u;
      }
      LED_SetBlink(byte, 0u);       /* период не меняем */
      return 0u;

    case REG_LED_BLINK_MS:
      if ((value != 0u) && ((value < 100u) || (value > 10000u)))
      {
        return 0x03u;
      }
      if (value == 0u)
      {
        return 0x03u;   /* 0 - это отсутствие периода, а не "по умолчанию" */
      }
      LED_SetBlinkPeriod(value);                 /* маску мигания не трогаем */
      return 0u;

    case REG_LCD_ROW:
      if (value >= PANEL_LCD_ROWS)
      {
        return 0x03u;
      }
      s_row = byte;
      return 0u;

    case REG_LCD_COL:
      if (value >= PANEL_LCD_COLS)
      {
        return 0x03u;
      }
      s_col = byte;
      return 0u;

    case REG_LCD_CHAR:
      regs_put_char(byte);
      return 0u;

    case REG_LCD_CMD:
      return regs_lcd_cmd(value);

    case REG_COMM_TIMEOUT:
      if ((value != 0u) && (value < 100u))
      {
        return 0x03u;
      }
      s_comm_timeout = value;
      return 0u;

    default:
      return 0x02u;   /* недопустимый адрес */
  }
}

void REGS_WriteString(const uint8_t *data, uint16_t qty)
{
  uint16_t i;

  for (i = 0u; i < qty; i++)
  {
    regs_put_char(data[i]);
  }
}

void REGS_SetSelftest(uint8_t state)
{
  s_selftest = state;
}

void REGS_AddFrameError(void)
{
  s_err_frame++;
  s_flags |= ST_FRAME_ERR;
}

void REGS_AddReject(void)
{
  s_err_reject++;
  s_flags |= ST_WRITE_REJECT;
}

void REGS_NoteRequest(void)
{
  s_last_request = HAL_GetTick();
}
