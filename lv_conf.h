#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH     16
#define LV_COLOR_16_SWAP   0
#define LV_MEM_SIZE        (256 * 1024)
#define LV_MEM_POOL_INCLUDE "lvgl_memory_pool.h"
#define LV_MEM_POOL_ALLOC  lvgl_memory_pool
#define LV_COLOR_SCREEN_TRANSP    0
#define LV_COLOR_RGB888_EXTRA_SIMILAR 1

#define LV_DPI_DEF         130

#define LV_ROUND           0
#define LV_USE_PERF_MONITOR   0
#define LV_USE_MEM_MONITOR    0
#define LV_USE_LOG            0
#define LV_LOG_LEVEL          LV_LOG_LEVEL_WARN

#define LV_USE_ANIMATION      0
#define LV_USE_PARALLEL_DRAW  0
#define LV_USE_GPU_STM32      0

#define LV_USE_FS_POSIX       0
#define LV_USE_FS_WIN32       0
#define LV_USE_FS_LINUX       0
#define LV_USE_FS_ESP32       0

#define LV_USE_MATH           1
#define LV_MATH_USE_LLVM      0
#define LV_MATH_USE_SQRT_CORDIC 1
#define LV_MATH_USE_TRIG_CORDIC 1

#define LV_USE_TINYJS         0
#define LV_USE_PYTHON         0
#define LV_USE_QT             0

#define LV_USE_FLOAT          0
#define LV_USE_INDEV          0
#define LV_USE_FRAGMENT       0

#define LV_USE_FLEX           1
#define LV_USE_GRID           0

#define LV_USE_FONT_PLACEHOLDER    1
#define LV_FONT_MONTSERRAT_12   1
#define LV_FONT_MONTSERRAT_14   1
#define LV_FONT_MONTSERRAT_20   1
#define LV_FONT_MONTSERRAT_24   1
#define LV_FONT_MONTSERRAT_34   1
#define LV_FONT_MONTSERRAT_48   1
#define LV_FONT_MONTS_10x19        0
#define LV_FONT_MONTS_8x16         0
#define LV_FONT_UNSCII             1
#define LV_FONT_UNSCII_8           1
#define LV_FONT_UNSCII_8           1
#define LV_FONT_UNSCII_16          0
#define LV_FONT_SOURCE_HAN_SANS_SC_14_CJK  0
#define LV_FONT_SOURCE_HAN_SANS_SC_16_CJK  0
#define LV_FONT_USE_CUSTOM_INCLUDE         0
#define LV_FONT_DEFAULT                    &lv_font_montserrat_14

#define LV_THEME_DEFAULT_DARK      0
#define LV_THEME_GRAY_CIRCULARITY  0
#define LV_THEME_DEFAULT           1
#define LV_THEME_DEFAULT_INIT      lv_theme_default_init
#define LV_THEME_DEFAULT_COLOR_PRIMARY   lv_color_hex(0x000000)
#define LV_THEME_DEFAULT_COLOR_SECONDARY lv_color_hex(0x000000)
#define LV_THEME_DEFAULT_FLAG      LV_THEME_DEFAULT_FLAG_NONE
#define LV_THEME_DEFAULT_BG_OPA    LV_OPA_COVER

#define LV_USE_BTN             1
#define LV_USE_BTNMATRIX       0
#define LV_USE_LINE            1
#define LV_USE_LABEL           1
#define LV_USE_IMAGE           1
#define LV_USE_ARC             0
#define LV_USE_BAR             0
#define LV_USE_CHECKBOX        0
#define LV_USE_DROPDOWN        0
#define LV_USE_SLIDER          0
#define LV_USE_SWITCH          0
#define LV_USE_TEXTAREA        0
#define LV_USE_TABLE           0
#define LV_USE_CALENDAR        0
#define LV_USE_CHART           0
#define LV_USE_CANVAS          1
#define LV_USE_MENU            0
#define LV_USE_TILEVIEW        0
#define LV_USE_WIN             0
#define LV_USE_SPINBOX         0
#define LV_USE_ROLLER          0
#define LV_USE_MSGBOX          0

#define LV_USE_SCALE           0
#define LV_USE_SPINNER         0
#define LV_USE_KEYBOARD        0
#define LV_USE_LED             0
#define LV_USE_LIST            0
#define LV_USE_TABVIEW         0

#define LV_USE_GUIDER_SIMULATOR 0
#define LV_USE_LOTTIE          0
#define LV_USE_BIDI            0
#define LV_USE_ARABIC_PERSIAN_CHARS 0

#define LV_USE_IMG_PNG         0
#define LV_USE_IMG_QR          0
#define LV_USE_IMG_BMP         0
#define LV_USE_IMG_GIF         0
#define LV_USE_IMG_RAW         0
#define LV_USE_IMG_RLE         0

#endif /*LV_CONF_H*/