/**
  ******************************************************************************
  * @file    panel.c
  * @brief   Верхний уровень панели управления: включение, приветствие,
  *          самодиагностика клавиш, главный цикл.
  *
  *  Сценарий включения (по ТЗ - версия ПО, диагностика клавиш):
  *      0.0 с  - экран: "ПУЛЬТ УПРАВЛЕНИЯ" / версия и адрес /
  *               "САМОДИАГНОСТИКА"; все три индикатора мигают 3 раза;
  *      1.2 с  - мигание закончилось, индикаторы горят постоянно;
  *      3.0 с  - итог: либо "ГОТОВ К РАБОТЕ", либо "ОШИБКА КЛАВИШ!",
  *               индикаторы гаснут и дальше управляются мастером.
  *
  *  Диагностика не блокирует процессор: пока идёт окно 3 с, панель уже
  *  отвечает по Modbus, иначе мастер решил бы, что связь потеряна.
  ******************************************************************************
  */

#include "panel.h"
#include "lcd.h"
#include "keypad.h"
#include "led.h"
#include "adc.h"
#include "regs.h"
#include "modbus.h"
#include "debug.h"

/* ------------------------------------------------------------------------- */
/*  Тексты на экране                                                          */
/*                                                                            */
/*  Строки записаны кодами знакогенератора дисплея, а не символами исходника: */
/*  так прошивка не зависит от кодировки файла (UTF-8/CP1251) и от настроек   */
/*  компилятора. Рядом в комментарии - читаемый оригинал.                     */
/* ------------------------------------------------------------------------- */

/* " ПАНЕЛЬ УПРАВЛЕНИЯ" */
static const char TXT_TITLE[]    = "\040\217\200\215\205\213\234\040\223\217\220\200\202\213\205\215\210\237";

/* "  САМОДИАГНОСТИКА" */
static const char TXT_SELFTEST[] = "\040\040\221\200\214\216\204\210\200\203\215\216\221\222\210\212\200";

/* "ГОТОВ К РАБОТЕ" */
static const char TXT_READY[]    = "\203\216\222\216\202\040\212\040\220\200\201\216\222\205";

/* "ОШИБКА КЛАВИШ!" */
static const char TXT_KEYERR[]   = "\216\230\210\201\212\200\040\212\213\200\202\210\230\041";

/* "  ПО " (начало строки версии) */
static const char TXT_PO[]       = "\040\040\217\216\040";

/* "  АДР 0x" */
static const char TXT_ADDR[]     = "\040\040\200\204\220\040\060\170";

static uint32_t s_boot_tick;
static uint8_t  s_boot_active;
static uint32_t s_alive_tick;      /* метка последней строки ALIVE */

/* ------------------------------ Вывод строк ------------------------------ */

/* Записать строку кодов в строку экрана и добить остаток пробелами. */
static void lcd_line(uint8_t row, const char *codes)
{
  uint8_t i = 0u;

  while ((i < PANEL_LCD_COLS) && (codes[i] != '\0'))
  {
    LCD_SetCharCode(row, i, (uint8_t)codes[i]);
    i++;
  }

  while (i < PANEL_LCD_COLS)
  {
    LCD_SetCharCode(row, i, 0x20u);
    i++;
  }
}

/* Десятичное число без ведущих нулей. Возвращает число знакомест. */
static uint8_t lcd_dec(uint8_t row, uint8_t col, uint16_t value)
{
  uint8_t digits[5];
  uint8_t n = 0u;
  uint8_t i;

  do
  {
    digits[n] = (uint8_t)('0' + (value % 10u));
    n++;
    value = (uint16_t)(value / 10u);
  } while ((value != 0u) && (n < 5u));

  for (i = 0u; i < n; i++)
  {
    LCD_SetCharCode(row, (uint8_t)(col + i), digits[n - 1u - i]);
  }

  return n;
}

/* Двузначное шестнадцатеричное число. Возвращает 2. */
static uint8_t lcd_hex2(uint8_t row, uint8_t col, uint8_t value)
{
  static const char hex[] = "0123456789ABCDEF";

  LCD_SetCharCode(row, col, (uint8_t)hex[(value >> 4) & 0x0Fu]);
  LCD_SetCharCode(row, (uint8_t)(col + 1u), (uint8_t)hex[value & 0x0Fu]);

  return 2u;
}

/* Строка 2: "  ПО 1.03  АДР 0x0A" - собирается из макросов, чтобы версия
   на экране не разошлась с версией, которую отдаёт регистр 0x0002. */
static void lcd_version_line(void)
{
  uint8_t col = 0u;

  col = (uint8_t)(col + LCD_PutStr(1u, col, TXT_PO));
  col = (uint8_t)(col + lcd_dec(1u, col, PANEL_FW_MAJOR));
  col = (uint8_t)(col + LCD_PutStr(1u, col, "."));

  if (PANEL_FW_MINOR < 10u)
  {
    col = (uint8_t)(col + LCD_PutStr(1u, col, "0"));
  }
  col = (uint8_t)(col + lcd_dec(1u, col, PANEL_FW_MINOR));

  col = (uint8_t)(col + LCD_PutStr(1u, col, TXT_ADDR));
  (void)lcd_hex2(1u, col, PANEL_MB_ADDRESS);
}

/* --------------------------- Сценарий включения -------------------------- */

static void boot_start(void)
{
  lcd_line(0u, TXT_TITLE);
  lcd_version_line();
  lcd_line(2u, TXT_SELFTEST);
  lcd_line(3u, "");

  LCD_Redraw();

  s_boot_tick   = HAL_GetTick();
  s_boot_active = 1u;

  KEYPAD_BootStart();
}

static void boot_poll(void)
{
  uint32_t elapsed;
  uint8_t  mask;

  if (s_boot_active == 0u)
  {
    return;
  }

  elapsed = (uint32_t)(HAL_GetTick() - s_boot_tick);

  /* Итог самодиагностики. */
  if (elapsed >= PANEL_BOOT_MS)
  {
    uint8_t stuck = KEYPAD_BootFinish();

    s_boot_active = 0u;

    if (stuck != 0u)
    {
      lcd_line(2u, TXT_KEYERR);
      REGS_SetSelftest(2u);
    }
    else
    {
      lcd_line(2u, TXT_READY);
      REGS_SetSelftest(1u);
    }

    DBG("SELFTEST: %s  stuck_mask=0x%03X  keys=0x%03X\r\n",
        (stuck != 0u) ? "FAIL" : "OK",
        (unsigned int)KEYPAD_StuckMask(),
        (unsigned int)KEYPAD_Mask());

    lcd_line(3u, "");
    LCD_Redraw();

    /* Дальше индикаторами распоряжается мастер. */
    LED_SetMask(0u);
    return;
  }

  /* Мигание: три вспышки по PANEL_BOOT_BLINK_MS, затем ровный свет. */
  if (elapsed < (uint32_t)(PANEL_BOOT_BLINK_MS * 2u * PANEL_BOOT_BLINK_CNT))
  {
    mask = (((elapsed / PANEL_BOOT_BLINK_MS) & 1u) != 0u) ? (uint8_t)LED_MASK_ALL : 0u;
  }
  else
  {
    mask = (uint8_t)LED_MASK_ALL;
  }

  LED_SetMask(mask);
}

/* --------------------------------- API ----------------------------------- */

void PANEL_Init(void)
{
  s_alive_tick = HAL_GetTick();

  /* Баннер печатается ДО инициализации модулей, а перед каждым модулем -
     короткий маркер. Если прошивка где-то встанет, в терминале останется
     последняя напечатанная строка, и сразу видно, на чём именно. */
  DBG("\r\n\r\n=== PANEL v%d.%02d  addr=0x%02X  115200 8N1 ===\r\n",
      (int)PANEL_FW_MAJOR, (int)PANEL_FW_MINOR, (int)PANEL_MB_ADDRESS);

  DBG("init: led ...\r\n");
  LED_Init();

  DBG("init: keypad ...\r\n");
  KEYPAD_Init();

  DBG("init: lcd ...\r\n");
  LCD_Init();

  DBG("init: adc ...\r\n");
  ADC_Init();

  DBG("init: regs ...\r\n");
  REGS_Init();

  DBG("init: modbus ...\r\n");
  MODBUS_Init();

  DBG("init: done, self-test 3 s\r\n");

  boot_start();
}

void PANEL_Poll(void)
{
  KEYPAD_Poll();   /* клавиатура, в том числе поиск залипания              */
  MODBUS_Poll();   /* разбор принятого кадра Modbus                        */
  ADC_Poll();      /* потенциометры "Скорость" и "Момент"                  */
  REGS_Poll();     /* вывод изменений экрана на дисплей                    */
  LED_Poll();      /* мигание индикаторов                                  */
  boot_poll();     /* сценарий включения                                   */

#if (PANEL_DEBUG_LOG == 1)
  /* Раз в 5 с - строка "жив, вот что вижу". Если её нет, значит программа
     не дошла до главного цикла. */
  if ((uint32_t)(HAL_GetTick() - s_alive_tick) >= 5000u)
  {
    s_alive_tick = HAL_GetTick();

    DBG("ALIVE t=%us rx_bytes=%u frames=%u keys=0x%03X adc S=%u T=%u\r\n",
        (unsigned int)(HAL_GetTick() / 1000u),
        (unsigned int)MODBUS_RxBytes(),
        (unsigned int)MODBUS_FramesOk(),
        (unsigned int)KEYPAD_Mask(),
        (unsigned int)ADC_Speed(),
        (unsigned int)ADC_Torque());
  }
#endif
}
