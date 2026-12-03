/**
  ******************************************************************************
  * @file    lcd.c
  * @brief   Драйвер дисплея WH2004A (4 строки x 20 символов), HD44780-совместимый.
  *
  *  Подключение (имена выводов - из main.h, сгенерированного CubeMX):
  *      DB4 -> LCD_D4_PIN_Pin      DB6 -> LCD_D6_PIN_Pin
  *      DB5 -> LCD_D5_PIN_Pin      DB7 -> LCD_D7_PIN_Pin
  *      RS  -> LCD_RS_PIN_Pin      E   -> LCD_E_PIN_Pin
  *      R/W притянут к GND, поэтому признак занятости не читается:
  *      все паузы выдерживаются по времени.
  *
  *  Если после запуска экран показывает "мусор" или символы задваиваются,
  *  почти всегда виноват порядок выводов DB4..DB7 в таблице s_db -
  *  он задаётся одной строкой на вывод, менять нужно только её.
  ******************************************************************************
  */

#include "lcd.h"
#include <string.h>

/* --------------------------- Карта выводов ------------------------------- */

typedef struct
{
  GPIO_TypeDef *port;
  uint16_t      pin;
} lcd_pin_t;

/* Младший разряд полубайта - DB4, старший - DB7. */
static const lcd_pin_t s_db[4] =
{
  { LCD_D4_PIN_GPIO_Port, LCD_D4_PIN_Pin },
  { LCD_D5_PIN_GPIO_Port, LCD_D5_PIN_Pin },
  { LCD_D6_PIN_GPIO_Port, LCD_D6_PIN_Pin },
  { LCD_D7_PIN_GPIO_Port, LCD_D7_PIN_Pin }
};

#define LCD_RS_PORT   LCD_RS_PIN_GPIO_Port
#define LCD_RS_PIN    LCD_RS_PIN_Pin
#define LCD_E_PORT    LCD_E_PIN_GPIO_Port
#define LCD_E_PIN     LCD_E_PIN_Pin

/* Адреса начала строк в DDRAM. У 20x4 они нелинейные:
   0x00, 0x40, 0x14 (0x40+20), 0x54 (0x40+20+20) - это не ошибка. */
static const uint8_t s_row_addr[PANEL_LCD_ROWS] = { 0x00u, 0x40u, 0x14u, 0x54u };

/* ------------------------------- Кэш экрана ------------------------------ */

/* s_want  - что должно быть на экране;
   s_shown - что уже отправлено в модуль;
   s_force - принудительная полная перерисовка (после сдвига экрана,
             когда соответствие кэша и DDRAM потеряно). */
static uint8_t s_want[PANEL_LCD_SIZE];
static uint8_t s_shown[PANEL_LCD_SIZE];
static uint8_t s_force;

/* ------------------------------ Низкий уровень --------------------------- */

/* Задержка "на глазок". Точность здесь не нужна: HD44780 допускает
   многократный запас, а при 16 МГц один оборот цикла - порядка микросекунды. */
static void lcd_delay_us(uint16_t us)
{
  uint8_t i;

  while (us-- != 0u)
  {
    for (i = 0u; i < 8u; i++)
    {
      __NOP();
    }
  }
}

/* Выдать полубайт: данные -> фронт E -> спад E. */
static void lcd_write_nibble(uint8_t nib)
{
  uint8_t i;

  for (i = 0u; i < 4u; i++)
  {
    HAL_GPIO_WritePin(s_db[i].port, s_db[i].pin,
                      (((nib >> i) & 1u) != 0u) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  }

  HAL_GPIO_WritePin(LCD_E_PORT, LCD_E_PIN, GPIO_PIN_SET);
  lcd_delay_us(2u);
  HAL_GPIO_WritePin(LCD_E_PORT, LCD_E_PIN, GPIO_PIN_RESET);
  lcd_delay_us(60u);          /* время выполнения команды с запасом */
}

/* rs = 0 - команда, rs = 1 - данные. */
static void lcd_write_byte(uint8_t value, uint8_t rs)
{
  HAL_GPIO_WritePin(LCD_RS_PORT, LCD_RS_PIN,
                    (rs != 0u) ? GPIO_PIN_SET : GPIO_PIN_RESET);

  lcd_write_nibble((uint8_t)(value >> 4));
  lcd_write_nibble((uint8_t)(value & 0x0Fu));
}

static void lcd_cmd(uint8_t cmd)
{
  lcd_write_byte(cmd, 0u);
}

static void lcd_data(uint8_t data)
{
  lcd_write_byte(data, 1u);
}

/* ------------------------------- API ------------------------------------- */

void LCD_Init(void)
{
  HAL_GPIO_WritePin(LCD_RS_PORT, LCD_RS_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_E_PORT, LCD_E_PIN, GPIO_PIN_RESET);

  /* Модуль после подачи питания не готов минимум 40 мс. */
  HAL_Delay(60u);

  /* Приведение в 8-битный режим, затем перевод в 4-битный:
     три посылки 0x03 и одна 0x02 - стандартная последовательность. */
  lcd_write_nibble(0x03u);
  HAL_Delay(5u);
  lcd_write_nibble(0x03u);
  HAL_Delay(1u);
  lcd_write_nibble(0x03u);
  HAL_Delay(1u);
  lcd_write_nibble(0x02u);
  HAL_Delay(1u);

  lcd_cmd(0x28u);   /* DL=0 (4 бита), N=1 (2 строки), F=0 (5x8) */
  lcd_cmd(0x0Cu);   /* дисплей включён, курсор и мигание выключены */
  lcd_cmd(0x06u);   /* автоинкремент адреса, экран не сдвигается   */
  lcd_cmd(0x01u);   /* очистка экрана                              */
  HAL_Delay(2u);

  memset(s_want,  0x20, sizeof(s_want));
  memset(s_shown, 0x20, sizeof(s_shown));
  s_force = 0u;
}

void LCD_Clear(void)
{
  lcd_cmd(0x01u);
  HAL_Delay(2u);

  /* После очистки в DDRAM однозначно пробелы - можно не перерисовывать. */
  memset(s_want,  0x20, sizeof(s_want));
  memset(s_shown, 0x20, sizeof(s_shown));
  s_force = 0u;
}

void LCD_Home(void)
{
  lcd_cmd(0x02u);
  HAL_Delay(2u);
}

void LCD_Display(uint8_t on)
{
  lcd_cmd((uint8_t)(0x08u | ((on != 0u) ? 0x04u : 0x00u)));
}

void LCD_Shift(int8_t dir)
{
  lcd_cmd((uint8_t)(0x18u | ((dir > 0) ? 0x04u : 0x00u)));
  HAL_Delay(1u);

  /* Содержимое DDRAM уехало относительно кэша - следующий вывод
     перепишет экран целиком. */
  s_force = 1u;
}

uint8_t LCD_ToCode(uint8_t cp1251)
{
  /* Стандартный "русский" знакогенератор:
     0x80..0x9F - А..Я, 0xA0..0xBF - а..я.
     В CP1251 те же буквы лежат в 0xC0..0xFF, то есть сдвиг ровно 0x40. */
  if (cp1251 >= 0xC0u)
  {
    return (uint8_t)(cp1251 - 0x40u);
  }

  /* Буквы, которых нет в этом знакогенераторе, заменяем ближайшими. */
  if (cp1251 == 0xA8u) { return 0x85u; }   /* Ё -> Е */
  if (cp1251 == 0xB8u) { return 0xA5u; }   /* ё -> е */

  if (cp1251 < 0x20u)  { return 0x20u; }   /* управляющие -> пробел */
  if (cp1251 == 0x7Fu) { return 0x20u; }

  return cp1251;
}

void LCD_SetCharCode(uint8_t row, uint8_t col, uint8_t code)
{
  if ((row >= PANEL_LCD_ROWS) || (col >= PANEL_LCD_COLS))
  {
    return;
  }

  s_want[(uint16_t)row * PANEL_LCD_COLS + col] = (code != 0u) ? code : 0x20u;
}

void LCD_SetCharCp(uint8_t row, uint8_t col, uint8_t cp1251)
{
  LCD_SetCharCode(row, col, LCD_ToCode(cp1251));
}

uint8_t LCD_GetCharCode(uint8_t row, uint8_t col)
{
  if ((row >= PANEL_LCD_ROWS) || (col >= PANEL_LCD_COLS))
  {
    return 0x20u;
  }

  return s_want[(uint16_t)row * PANEL_LCD_COLS + col];
}

uint8_t LCD_PutStr(uint8_t row, uint8_t col, const char *codes)
{
  uint8_t n = 0u;

  if ((row >= PANEL_LCD_ROWS) || (col >= PANEL_LCD_COLS) || (codes == 0))
  {
    return 0u;
  }

  while ((codes[n] != '\0') && ((uint8_t)(col + n) < PANEL_LCD_COLS))
  {
    LCD_SetCharCode(row, (uint8_t)(col + n), (uint8_t)codes[n]);
    n++;
  }

  return n;
}

void LCD_Redraw(void)
{
  uint8_t  r;
  uint8_t  col;
  uint16_t idx;

  for (r = 0u; r < PANEL_LCD_ROWS; r++)
  {
    col = 0u;

    while (col < PANEL_LCD_COLS)
    {
      idx = (uint16_t)r * PANEL_LCD_COLS + col;

      if ((s_force == 0u) && (s_want[idx] == s_shown[idx]))
      {
        col++;
        continue;
      }

      /* Ставим курсор и выводим подряд все изменившиеся символы строки:
         меньше служебных посылок - быстрее и без мерцания. */
      lcd_cmd((uint8_t)(0x80u | (s_row_addr[r] + col)));

      while ((col < PANEL_LCD_COLS) &&
             ((s_force != 0u) || (s_want[idx] != s_shown[idx])))
      {
        lcd_data(s_want[idx]);
        s_shown[idx] = s_want[idx];
        col++;
        idx++;
      }
    }
  }

  s_force = 0u;
}
