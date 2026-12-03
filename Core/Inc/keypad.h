/**
  ******************************************************************************
  * @file    keypad.h
  * @brief   Матричная клавиатура 3x3: опрос, антидребезг, коды клавиш.
  ******************************************************************************
  */

#ifndef PANEL_KEYS_H
#define PANEL_KEYS_H

#include "panel_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Коды клавиш. В исходном описании у всех клавиш стоял код 010h - это
   опечатка, коды разведены по порядку, принятому в ТЗ на обмен:
   PRG, RUN, M, STOP, LEFT, UP, DOWN, RIGHT, ENTER. 0xFF - неисправность. */
#define KEY_NONE        0x00u
#define KEY_PRG         0x01u
#define KEY_RUN         0x02u
#define KEY_M           0x03u
#define KEY_STOP        0x04u
#define KEY_LEFT        0x05u
#define KEY_UP          0x06u
#define KEY_DOWN        0x07u
#define KEY_RIGHT       0x08u
#define KEY_ENTER       0x09u
#define KEY_ERROR       0xFFu

/* Бит маски для клавиши с кодом code: PRG -> бит 0, ... ENTER -> бит 8. */
#define KEY_BIT(code)   ((uint16_t)(1u << ((code) - 1u)))

/* Перевод выводов в рабочее состояние: строки - "открытый коллектор",
   столбцы - входы с подтяжкой. Вызывать после MX_GPIO_Init(). */
void     KEYPAD_Init(void);

/* Периодический вызов из главного цикла: сам держит темп PANEL_KEY_SCAN_MS. */
void     KEYPAD_Poll(void);

/* Диагностика залипания при включении. BootStart() - перед первым опросом,
   BootFinish() - по истечении PANEL_BOOT_MS. Возвращает 1, если найдены
   замкнутые клавиши (тогда регистр кода клавиши выдаёт KEY_ERROR). */
void     KEYPAD_BootStart(void);
uint8_t  KEYPAD_BootFinish(void);

/* Текущее устойчивое состояние матрицы (9 бит, 1 - нажата). */
uint16_t KEYPAD_Mask(void);

/* Код последней нажатой клавиши. Хранится до следующего нажатия,
   сам не сбрасывается: мастер сравнивает счётчик событий. */
uint8_t  KEYPAD_Code(void);

/* Счётчик нажатий (растёт на каждое новое нажатие, переполняется по кругу). */
uint16_t KEYPAD_EventCount(void);

/* Маска клавиш, замкнутых на момент подачи питания. */
uint16_t KEYPAD_StuckMask(void);

/* Длительность удержания текущей клавиши, мс (0, если ничего не нажато). */
uint16_t KEYPAD_HoldMs(void);

/* 1 - была неисправность: залипание при включении или удержание
   дольше PANEL_KEY_STUCK_MS в процессе работы. */
uint8_t  KEYPAD_Fault(void);

#ifdef __cplusplus
}
#endif

#endif /* PANEL_KEYS_H */
