/**
 * @file    app_types.h
 * @brief   Types shared between tasks (queue messages, settings, scores).
 *          Pure C, no HAL: also compiled by the PC unit tests / renderer.
 */
#ifndef APP_TYPES_H
#define APP_TYPES_H

#include <stdint.h>

/* ---------------- Directions ---------------------------------------------- */
typedef enum
{
  DIR_NONE = 0,
  DIR_UP,
  DIR_DOWN,
  DIR_LEFT,
  DIR_RIGHT
} Dir;

/* ---------------- Input queue: InputTask / UART -> gameTask ---------------- */
typedef enum
{
  IN_DIR = 1,        /* code = Dir, flags may carry IN_FLAG_REPEAT             */
  IN_BTN,            /* code = InButton, flags may carry IN_FLAG_LONG          */
  IN_TAP,            /* x, y = screen position of a short touch                */
  IN_SWIPE,          /* code = Dir of the swipe                                */
  IN_CMD             /* code = InCommand (from the UART console)               */
} InType;

typedef enum
{
  BTN_SW = 0,        /* joystick push button (PG2)                             */
  BTN_B1             /* blue USER button (PA0)                                 */
} InButton;

typedef enum
{
  CMD_INFO = 0,      /* print a diagnostics report on the UART                 */
  CMD_STANDBY,       /* enter Standby now                                      */
  CMD_CLEAR_SCORES
} InCommand;

typedef enum
{
  SRC_JOYSTICK = 0,
  SRC_TILT,
  SRC_TOUCH,
  SRC_BUTTON,
  SRC_UART
} InSource;

#define IN_FLAG_REPEAT   0x01u
#define IN_FLAG_LONG     0x02u

typedef struct
{
  uint8_t type;      /* InType   */
  uint8_t code;
  uint8_t flags;
  uint8_t source;    /* InSource */
  int16_t x;
  int16_t y;
} InputEvent;

/* ---------------- Feedback queue: gameTask -> FeedbackTask ----------------- */
typedef enum
{
  FB_NONE = 0,
  FB_HIT_WALL,       /* required by the topic: buzzer + strong vibration       */
  FB_HIT_SELF,
  FB_HIT_OBSTACLE,
  FB_EAT_FOOD,
  FB_EAT_BONUS,
  FB_BONUS_SPAWN,
  FB_NEAR_WALL,      /* proximity warning: light vibration + tick              */
  FB_MENU_MOVE,
  FB_MENU_CLICK,
  FB_PAUSE,
  FB_RESUME,
  FB_COUNTDOWN,
  FB_GO,
  FB_NEW_RECORD,
  FB_STARTUP,
  FB_STANDBY,
  FB_TEST_BUZZER,
  FB_TEST_MOTOR,
  FB_STOP_ALL,
  FB_COUNT
} FeedbackEvent;

/* ---------------- Settings / high scores ---------------------------------- */
typedef enum { MODE_CLASSIC = 0, MODE_OBSTACLES, MODE_COUNT } GameMode;
typedef enum { LEVEL_EASY = 0, LEVEL_NORMAL, LEVEL_HARD, LEVEL_COUNT } Level;
typedef enum { THEME_NEON = 0, THEME_NOKIA, THEME_COUNT } ThemeId;
typedef enum { FBMODE_ALL = 0, FBMODE_VIBE, FBMODE_MUTE, FBMODE_COUNT } FeedbackMode;
typedef enum { CTRL_JOYSTICK = 0, CTRL_TILT, CTRL_COUNT } ControlMode;

typedef struct
{
  uint8_t mode;      /* GameMode     */
  uint8_t level;     /* Level        */
  uint8_t theme;     /* ThemeId      */
  uint8_t feedback;  /* FeedbackMode */
  uint8_t control;   /* ControlMode  */
  uint8_t reserved[3];
} Settings;

#define HS_COUNT 3

typedef struct
{
  uint32_t score;
  uint16_t length;
  uint8_t  level;
  uint8_t  mode;
} ScoreEntry;

typedef struct
{
  ScoreEntry top[HS_COUNT];
} HighScores;

/* ---------------- Diagnostics snapshot (filled by the platform) ----------- */
typedef struct
{
  uint16_t adc_x, adc_y;          /* filtered ADC values                      */
  uint16_t center_x, center_y;    /* calibrated centre                        */
  uint8_t  joy_dir;               /* Dir currently held                       */
  uint8_t  sw_down, b1_down;
  uint8_t  touch_down;
  int16_t  touch_x, touch_y;
  uint8_t  gyro_ok;
  uint8_t  gyro_id;
  int16_t  gyro_dps[3];
  uint32_t heap_free, heap_min;
  uint16_t stack_free[4];         /* words: game, input, feedback, storage    */
  uint8_t  cpu_load;              /* percent                                  */
  uint8_t  fps;
  uint8_t  frame_ms;
  uint32_t uptime_s;
  uint32_t boot_count;
  uint32_t standby_count;
  uint32_t flash_seq;             /* sequence number of the last flash record */
  uint8_t  reset_cause;           /* see BootInfo                             */
} DiagInfo;

/* Why the MCU started (reported on screen and on the UART) */
typedef enum
{
  BOOT_POWER_ON = 0,
  BOOT_PIN_RESET,
  BOOT_SOFTWARE,
  BOOT_WATCHDOG,
  BOOT_STANDBY_WAKE
} BootCause;

#endif /* APP_TYPES_H */
