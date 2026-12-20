#include "cal_layout.h"

bool cal_calculate_layout(int first_weekday, int day_count, int today, CalendarMonthLayout *out) {
    if (!out || first_weekday < 0 || first_weekday >= kCalWeekdays ||
        day_count <= 0 || today <= 0 || today > day_count) return false;

    int today_index = first_weekday + today - 1;
    int today_row = today_index / kCalWeekdays;
    bool needs_sixth_row = first_weekday + day_count > kCalWeekdays * kCalVisibleRows;

    out->first_weekday = first_weekday;
    out->day_count = day_count;
    out->row_offset = needs_sixth_row && today_row >= kCalVisibleRows ? 1 : 0;
    return true;
}

bool cal_day_position(const CalendarMonthLayout &layout, int day, int *row, int *col) {
    if (row) *row = -1;
    if (col) *col = -1;
    if (!row || !col || layout.first_weekday < 0 ||
        layout.day_count <= 0 || day <= 0 || day > layout.day_count) return false;

    int index = layout.first_weekday + day - 1;
    int r = index / kCalWeekdays - layout.row_offset;
    if (r < 0 || r >= kCalVisibleRows) return false;
    *row = r;
    *col = index % kCalWeekdays;
    return true;
}

int cal_month_key(const struct tm &local) {
    return (local.tm_year + 1900) * 12 + local.tm_mon;
}

void cal_format_day_text(char *out, size_t out_len, int day) {
    if (!out || out_len < 2) return;
    if (day < 10) {
        out[0] = '0' + day;
        out[1] = '\0';
        return;
    }
    if (out_len >= 3) {
        out[0] = '0' + day / 10;
        out[1] = '0' + day % 10;
        out[2] = '\0';
    }
}