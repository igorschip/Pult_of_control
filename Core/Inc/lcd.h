/**
  ******************************************************************************
  * @file    lcd.h
  * @brief   Дисплей WH2004A 4x20, четырёхбитный интерфейс.
  ******************************************************************************
  */

#ifndef PANEL_LCD_H
#define PANEL_LCD_H

#include "panel_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Инициализация: последовательность HD44780, очистка экрана, обнуление кэша. */
void    LCD_Init(void);

/* Аппаратные команды. LCD_Clear и LCD_Home сбрасывают кэш целиком. */
void    LCD_Clear(void);
void    LCD_Home(void);
void    LCD_Display(uint8_t on);
void    LCD_Shift(int8_t dir);          /* dir > 0 - вправо, иначе влево */

/* Запись символа в буфер экрана. Пока в DDRAM ничего не уходит:
   физически экран обновляется в LCD_Redraw(), и только для тех позиций,
   которые реально изменились. Это экономит шину и убирает мерцание. */
void    LCD_SetCharCode(uint8_t row, uint8_t col, uint8_t code);
void    LCD_SetCharCp(uint8_t row, uint8_t col, uint8_t cp1251);

/* Чтение из буфера (то, что должно светиться, а не то, что успело уйти). */
uint8_t LCD_GetCharCode(uint8_t row, uint8_t col);

/* Запись строки в кодах шрифта дисплея (не CP1251!). Возвращает число
   записанных символов, остаток строки не трогает. */
uint8_t LCD_PutStr(uint8_t row, uint8_t col, const char *codes);

/* Перерисовать изменившиеся знакоместа. */
void    LCD_Redraw(void);

/* Пересчёт байта CP1251 в код знакогенератора дисплея. */
uint8_t LCD_ToCode(uint8_t cp1251);

#ifdef __cplusplus
}
#endif

#endif /* PANEL_LCD_H */
