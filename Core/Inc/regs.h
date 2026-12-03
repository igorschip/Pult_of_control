/**
  ******************************************************************************
  * @file    regs.h
  * @brief   Карта регистров панели управления (адресное пространство Modbus).
  *
  *  Вся периферия панели (дисплей, индикаторы, клавиатура, потенциометры)
  *  представлена как регистры, к которым мастер обращается стандартными
  *  функциями Modbus. Адреса - 16-битные, нумерация с нуля (как в ПЛК).
  *
  *  Значения - 16-битные слова. Символы занимают младший байт слова,
  *  старший байт нулевой: так мастеру не нужно помнить про упаковку.
  ******************************************************************************
  */

#ifndef PANEL_REGS_H
#define PANEL_REGS_H

#include "panel_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ======================= 0x00xx: состояние и версии ====================== */

/* Флаги состояния. 0x0000 при исправной панели: проверка "панель в норме"
   сводится к сравнению регистра с нулём. */
#define REG_STATUS              0x0000u
#define ST_KEY_STUCK_BOOT       0x0001u  /* залипание клавиш при включении     */
#define ST_KEY_STUCK_RUN        0x0002u  /* клавиша удерживается дольше 3 с     */
#define ST_ADC_FAULT            0x0004u  /* АЦП не отвечает                     */
#define ST_FRAME_ERR            0x0008u  /* был кадр с ошибкой CRC/длины        */
#define ST_LINK_LOST            0x0010u  /* мастер молчит дольше таймаута       */
#define ST_WRITE_REJECT         0x0020u  /* была отклонённая запись             */

#define REG_DEV_TYPE            0x0001u  /* 0x0001 - панель управления ПЧ       */
#define REG_FW_VERSION          0x0002u  /* 0x0103 = версия 1.03                */
#define REG_PROTO_VERSION       0x0003u  /* 0x0100 = версия карты регистров     */
#define REG_SELFTEST            0x0004u  /* 0 - идёт, 1 - норма, 2 - ошибка     */
#define REG_UPTIME_S            0x0005u  /* секунды с момента включения         */
#define REG_UPTIME_M            0x0006u  /* минуты с момента включения          */
#define REG_ERR_FRAME           0x0007u  /* счётчик ошибок кадра                */
#define REG_ERR_REJECT          0x0008u  /* счётчик отклонённых записей         */
#define REG_CMD                 0x0009u  /* команды (запись)                    */

/* Значения регистра команд. */
#define CMD_CLEAR_ERRORS        0x0001u  /* сбросить счётчики и флаги ошибок    */
#define CMD_RESET               0xA55Au  /* программная перезагрузка панели     */

/* ============================= 0x0010: клавиши =========================== */

#define REG_KEY_CODE            0x0010u  /* код последней нажатой клавиши       */
#define REG_KEY_EVENT           0x0011u  /* счётчик нажатий                     */
#define REG_KEY_MASK            0x0012u  /* текущее поле матрицы, биты 0..8     */
#define REG_KEY_STUCK           0x0013u  /* залипшие при включении              */
#define REG_KEY_HOLD            0x0014u  /* время удержания, шаг 10 мс          */

/* ========================== 0x0020: индикаторы ========================== */

#define REG_LED_CHARGED         0x0020u  /* "Заряжено"    0/1                   */
#define REG_LED_READY           0x0021u  /* "Готовность"  0/1                   */
#define REG_LED_RUN             0x0022u  /* "Работа"      0/1                   */
#define REG_LED_MASK            0x0023u  /* все три сразу, биты 0..2            */
#define REG_LED_BLINK_MASK      0x0024u  /* какие мигают, биты 0..2             */
#define REG_LED_BLINK_MS        0x0025u  /* период мигания, мс (100..10000)     */

/* ============================= 0x0030: дисплей =========================== */

#define REG_LCD_ROW             0x0030u  /* строка курсора, 0..3                */
#define REG_LCD_COL             0x0031u  /* столбец курсора, 0..19              */
#define REG_LCD_CHAR            0x0032u  /* символ в позицию курсора + сдвиг    */
#define REG_LCD_CMD             0x0033u  /* команды дисплея (запись)            */
#define REG_LCD_STR             0x0034u  /* строка символов (только FC 0x10)    */

/* Значения регистра команд дисплея. */
#define LCD_CMD_CLEAR           0x0001u
#define LCD_CMD_HOME            0x0002u
#define LCD_CMD_ON              0x0003u
#define LCD_CMD_OFF             0x0004u
#define LCD_CMD_SHIFT_LEFT      0x0005u
#define LCD_CMD_SHIFT_RIGHT     0x0006u

/* =============================== 0x0040: АЦП ============================ */

#define REG_ADC_TORQUE          0x0040u  /* "Момент",   0..1000                 */
#define REG_ADC_SPEED           0x0041u  /* "Скорость", 0..1000                 */
#define REG_ADC_TORQUE_RAW      0x0042u  /* сырой отсчёт 0..4095                */
#define REG_ADC_SPEED_RAW       0x0043u  /* сырой отсчёт 0..4095                */

/* ============================ 0x0050: связь ============================= */

#define REG_COMM_TIMEOUT        0x0050u  /* мс; 0 - контроль выключен           */
#define REG_LINK_STATE          0x0051u  /* 0 - связь есть, 1 - потеряна        */
#define REG_UART_RX_BYTES       0x0052u  /* принято байт всего (диагностика)    */
#define REG_MB_FRAMES_OK        0x0053u  /* принято корректных кадров           */

/* ====================== 0x0100..0x014F: экран целиком =================== */
/* 80 слов, построчно: [строка * 20 + столбец]. Символы - CP1251. */
#define REG_SCREEN              0x0100u

/* ------------------------------- API ------------------------------------ */

void     REGS_Init(void);
void     REGS_Poll(void);

uint8_t  REGS_IsReadable(uint16_t addr);
uint8_t  REGS_IsWritable(uint16_t addr);

uint16_t REGS_ReadValue(uint16_t addr);

/* 0 - успешно, иначе код исключения Modbus (0x02 - недопустимый адрес,
   0x03 - недопустимое значение). */
uint8_t  REGS_WriteValue(uint16_t addr, uint16_t value);

/* Запись строки символов от текущего курсора (регистр REG_LCD_STR). */
void     REGS_WriteString(const uint8_t *data, uint16_t qty);

/* Служебное: отметить события для регистра состояния. */
void     REGS_SetSelftest(uint8_t state);
void     REGS_AddFrameError(void);
void     REGS_AddReject(void);
void     REGS_NoteRequest(void);

#ifdef __cplusplus
}
#endif

#endif /* PANEL_REGS_H */
