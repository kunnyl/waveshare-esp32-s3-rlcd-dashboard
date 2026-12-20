#pragma once

#include <stddef.h>
#include <time.h>

inline constexpr int kCalWeekdays = 7;
inline constexpr int kCalVisibleRows = 5;

struct CalendarMonthLayout {
    int first_weekday = 0;
    int day_count = 0;
    int row_offset = 0;
};

bool cal_calculate_layout(int first_weekday, int day_count, int today, CalendarMonthLayout *out);
bool cal_day_position(const CalendarMonthLayout &layout, int day, int *row, int *col);
int cal_month_key(const struct tm &local);
void cal_format_day_text(char *out, size_t out_len, int day);