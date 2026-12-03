/**
  ******************************************************************************
  * @file    keypad.c
  * @brief   Матричная клавиатура 3x3 (S1..S9) на выводах PB0..PB2 / PB6..PB8.
  *
  *  Фактическое подключение (по main.h этой платы):
  *      KEYPAD_COL1..3 = PB6, PB7, PB8 - выходы, МК прижимает их к нулю;
  *      KEYPAD_LIN1..3 = PB0, PB1, PB2 - входы, к ним же подтяжки 10 кОм.
  *  Поэтому обход идёт по столбцам (COL), а читаются строки (LIN): подтяжки
  *  должны стоять именно на читаемых линиях, иначе уровень "в воздухе".
  *  Одновременно прижат только один выход, поэтому "призрачных" нажатий
  *  (ghost keys) не возникает.
  *
  *  Если поменять местами выходы и входы, флаг PANEL_KEYPAD_ROWS_ARE_COL
  *  в panel_config.h переключает и схему обхода, и нумерацию битов маски.
  *
  *  Соответствие клавиш (схема электрическая принципиальная, лист 3):
  *      LIN PB0: PRG(COL1)   RUN(COL2)   LEFT(COL3)
  *      LIN PB1: ENTER(COL1) DOWN(COL2)  UP(COL3)
  *      LIN PB2: RIGHT(COL1) STOP(COL2)  M(COL3)
  *  Номер бита маски = LIN * 3 + COL, то есть бит 0 - это S1 (PRG).
  ******************************************************************************
  */

#include "keypad.h"

/* --------------------------- Карта выводов ------------------------------- */

typedef struct
{
  GPIO_TypeDef *port;
  uint16_t      pin;
} kp_pin_t;

#if (PANEL_KEYPAD_ROWS_ARE_COL == 1)
  #define ROW1_PORT   KEYPAD_COL1_GPIO_Port
  #define ROW1_PIN    KEYPAD_COL1_Pin
  #define ROW2_PORT   KEYPAD_COL2_GPIO_Port
  #define ROW2_PIN    KEYPAD_COL2_Pin
  #define ROW3_PORT   KEYPAD_COL3_GPIO_Port
  #define ROW3_PIN    KEYPAD_COL3_Pin
  #define COL1_PORT   KEYPAD_LIN1_GPIO_Port
  #define COL1_PIN    KEYPAD_LIN1_Pin
  #define COL2_PORT   KEYPAD_LIN2_GPIO_Port
  #define COL2_PIN    KEYPAD_LIN2_Pin
  #define COL3_PORT   KEYPAD_LIN3_GPIO_Port
  #define COL3_PIN    KEYPAD_LIN3_Pin
#else
  #define ROW1_PORT   KEYPAD_LIN1_GPIO_Port
  #define ROW1_PIN    KEYPAD_LIN1_Pin
  #define ROW2_PORT   KEYPAD_LIN2_GPIO_Port
  #define ROW2_PIN    KEYPAD_LIN2_Pin
  #define ROW3_PORT   KEYPAD_LIN3_GPIO_Port
  #define ROW3_PIN    KEYPAD_LIN3_Pin
  #define COL1_PORT   KEYPAD_COL1_GPIO_Port
  #define COL1_PIN    KEYPAD_COL1_Pin
  #define COL2_PORT   KEYPAD_COL2_GPIO_Port
  #define COL2_PIN    KEYPAD_COL2_Pin
  #define COL3_PORT   KEYPAD_COL3_GPIO_Port
  #define COL3_PIN    KEYPAD_COL3_Pin
#endif

static const kp_pin_t s_drive[3] =
{
  { ROW1_PORT, ROW1_PIN },
  { ROW2_PORT, ROW2_PIN },
  { ROW3_PORT, ROW3_PIN }
};

static const kp_pin_t s_read[3] =
{
  { COL1_PORT, COL1_PIN },
  { COL2_PORT, COL2_PIN },
  { COL3_PORT, COL3_PIN }
};

/* Код клавиши по (строка, столбец). */
static const uint8_t s_key_map[3][3] =
{
  /*            столбец 0   столбец 1   столбец 2 */
  /* строка 0 */ { KEY_PRG,   KEY_RUN,   KEY_LEFT  },
  /* строка 1 */ { KEY_ENTER, KEY_DOWN,  KEY_UP    },
  /* строка 2 */ { KEY_RIGHT, KEY_STOP,  KEY_M     }
};

#define KEYPAD_MASK_ALL   0x01FFu   /* девять клавиш: биты 0..8 */

/* ------------------------------- Состояние ------------------------------- */

static uint16_t s_raw_prev;        /* предыдущий сырой отсчёт               */
static uint16_t s_stable;          /* устойчивое (после антидребезга) поле  */
static uint8_t  s_stable_cnt;      /* счётчик одинаковых отсчётов           */
static uint32_t s_last_scan;       /* метка последнего опроса               */

static uint8_t  s_code;            /* код последней нажатой клавиши         */
static uint16_t s_events;          /* счётчик нажатий                       */
static uint32_t s_hold_tick;       /* метка начала удержания                */
static uint8_t  s_hold_active;

static uint8_t  s_boot_active;     /* идёт окно диагностики при включении   */
static uint16_t s_boot_seen;       /* клавиши, виденные хотя бы раз         */
static uint16_t s_boot_open;       /* клавиши, виденные хотя бы раз отпущенными */
static uint16_t s_stuck_mask;      /* залипшие при включении                */
static uint8_t  s_fault;           /* общий признак неисправности клавиатуры*/

/* ------------------------------ Низкий уровень --------------------------- */

static void keys_delay_us(uint16_t us)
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

static uint8_t keys_count(uint16_t mask)
{
  uint8_t n = 0u;

  while (mask != 0u)
  {
    n = (uint8_t)(n + (mask & 1u));
    mask >>= 1;
  }

  return n;
}

/* Однократный проход по матрице. 1 в бите - клавиша нажата.
   Номер бита = LIN * 3 + COL, то есть соответствует физической позиции
   клавиши по таблице из схемы, независимо от того, какая из групп линий
   является выходом. */
static uint16_t keys_scan(void)
{
  uint16_t mask = 0u;
  uint8_t  r;
  uint8_t  c;
  uint8_t  i;
  uint8_t  bit;

  for (r = 0u; r < 3u; r++)
  {
    /* Прижимаем только текущую управляемую линию, остальные отпущены
       (в режиме "открытый коллектор" запись 1 = высокий импеданс). */
    for (i = 0u; i < 3u; i++)
    {
      HAL_GPIO_WritePin(s_drive[i].port, s_drive[i].pin,
                        (i == r) ? GPIO_PIN_RESET : GPIO_PIN_SET);
    }

    /* Пауза на перезаряд ёмкостей линий (по схеме на клавишах 220 пФ). */
    keys_delay_us(40u);

    for (c = 0u; c < 3u; c++)
    {
      if (HAL_GPIO_ReadPin(s_read[c].port, s_read[c].pin) == GPIO_PIN_RESET)
      {
#if (PANEL_KEYPAD_ROWS_ARE_COL == 1)
        /* Управляем COL (r), читаем LIN (c). */
        bit = (uint8_t)(c * 3u + r);
#else
        /* Управляем LIN (r), читаем COL (c). */
        bit = (uint8_t)(r * 3u + c);
#endif
        mask = (uint16_t)(mask | (uint16_t)(1u << bit));
      }
    }
  }

  /* Все управляемые линии обратно в высокий импеданс. */
  for (i = 0u; i < 3u; i++)
  {
    HAL_GPIO_WritePin(s_drive[i].port, s_drive[i].pin, GPIO_PIN_SET);
  }

  return mask;
}

/* Обработка смены устойчивого состояния матрицы. */
static void keys_accept(uint16_t mask)
{
  uint8_t code = KEY_NONE;
  uint8_t i;

  if (keys_count(mask) == 1u)
  {
    for (i = 0u; i < 9u; i++)
    {
      if ((mask & (uint16_t)(1u << i)) != 0u)
      {
        code = s_key_map[i / 3u][i % 3u];
        break;
      }
    }
  }

  if (mask != 0u)
  {
    if (s_hold_active == 0u)
    {
      s_hold_active = 1u;
      s_hold_tick = HAL_GetTick();
    }
  }
  else
  {
    s_hold_active = 0u;
  }

  if (code != KEY_NONE)
  {
    s_code = code;
    s_events++;
  }
}

/* ------------------------------- API ------------------------------------- */

void KEYPAD_Init(void)
{
  GPIO_InitTypeDef gpio = {0};
  uint8_t i;

  /* Управляемые линии (COL/PB6..PB8): выход "открытый коллектор",
     в покое отпущены (высокий импеданс). */
  gpio.Mode  = GPIO_MODE_OUTPUT_OD;
  gpio.Pull  = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;

  for (i = 0u; i < 3u; i++)
  {
    gpio.Pin = s_drive[i].pin;
    HAL_GPIO_WritePin(s_drive[i].port, s_drive[i].pin, GPIO_PIN_SET);
    HAL_GPIO_Init(s_drive[i].port, &gpio);
  }

  /* Читаемые линии (LIN/PB0..PB2): вход с подтяжкой к питанию (внешние
     10 кОм плюс внутренняя). На STM32F1 подтяжка задаётся битом ODR,
     поэтому сначала выставляем 1, потом настраиваем режим. */
  gpio.Mode = GPIO_MODE_INPUT;
  gpio.Pull = GPIO_PULLUP;

  for (i = 0u; i < 3u; i++)
  {
    gpio.Pin = s_read[i].pin;
    HAL_GPIO_WritePin(s_read[i].port, s_read[i].pin, GPIO_PIN_SET);
    HAL_GPIO_Init(s_read[i].port, &gpio);
    HAL_GPIO_WritePin(s_read[i].port, s_read[i].pin, GPIO_PIN_SET);
  }

  s_raw_prev    = 0u;
  s_stable      = 0u;
  s_stable_cnt  = 0u;
  s_last_scan   = 0u;
  s_code        = KEY_NONE;
  s_events      = 0u;
  s_hold_active = 0u;
  s_hold_tick   = 0u;
  s_boot_active = 0u;
  s_boot_seen   = 0u;
  s_boot_open   = 0u;
  s_stuck_mask  = 0u;
  s_fault       = 0u;
}

void KEYPAD_Poll(void)
{
  uint32_t now = HAL_GetTick();
  uint16_t raw;

  if ((uint32_t)(now - s_last_scan) < PANEL_KEY_SCAN_MS)
  {
    return;
  }
  s_last_scan = now;

  raw = keys_scan();

  /* Накопление для поиска залипших клавиш в окне самодиагностики. */
  if (s_boot_active != 0u)
  {
    s_boot_seen = (uint16_t)(s_boot_seen | raw);
    s_boot_open = (uint16_t)(s_boot_open | (uint16_t)(~raw & KEYPAD_MASK_ALL));
  }

  /* Антидребезг: новое состояние принимается после PANEL_KEY_DEBOUNCE_CNT
     одинаковых отсчётов подряд. */
  if (raw == s_raw_prev)
  {
    if (s_stable_cnt < 250u)
    {
      s_stable_cnt++;
    }
  }
  else
  {
    s_raw_prev   = raw;
    s_stable_cnt = 0u;
  }

  if ((s_stable_cnt >= PANEL_KEY_DEBOUNCE_CNT) && (raw != s_stable))
  {
    s_stable = raw;
    keys_accept(raw);
  }

  /* Удержание дольше порога - неисправность клавиатуры (по ТЗ такое
     состояние фиксируется при включении; в работе только сообщаем). */
  if ((s_hold_active != 0u) &&
      ((uint32_t)(now - s_hold_tick) > PANEL_KEY_STUCK_MS))
  {
    s_fault = 1u;
  }
}

void KEYPAD_BootStart(void)
{
  s_boot_active = 1u;
  s_boot_seen   = 0u;
  s_boot_open   = 0u;
  s_stuck_mask  = 0u;
}

uint8_t KEYPAD_BootFinish(void)
{
  s_boot_active = 0u;

  /* Залипла та клавиша, которая была замкнута всё окно и ни разу не
     оказалась разомкнутой. */
  s_stuck_mask = (uint16_t)(s_boot_seen & (uint16_t)(~s_boot_open) & KEYPAD_MASK_ALL);

  if (s_stuck_mask != 0u)
  {
    s_code  = KEY_ERROR;
    s_fault = 1u;
    return 1u;
  }

  return 0u;
}

uint16_t KEYPAD_Mask(void)
{
  return s_stable;
}

uint8_t KEYPAD_Code(void)
{
  return s_code;
}

uint16_t KEYPAD_EventCount(void)
{
  return s_events;
}

uint16_t KEYPAD_StuckMask(void)
{
  return s_stuck_mask;
}

uint16_t KEYPAD_HoldMs(void)
{
  if (s_hold_active == 0u)
  {
    return 0u;
  }

  return (uint16_t)(HAL_GetTick() - s_hold_tick);
}

uint8_t KEYPAD_Fault(void)
{
  return s_fault;
}
