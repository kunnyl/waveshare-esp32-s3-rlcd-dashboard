#pragma once

#include <stddef.h>
#include <time.h>

constexpr size_t kCalSubtextSize = 16;

struct CalDayInfo {
    int year = 0;
    int month = 0;
    int day = 0;
    int lunar_year = 0;
    int lunar_month = 0;
    int lunar_day = 0;
    bool lunar_leap = false;
    char subtext[kCalSubtextSize] = {};
};

bool cal_day_info(const struct tm &local, CalDayInfo *info);
const char* cal_lunar_day_text(const CalDayInfo &info);
const char* cal_lunar_month_text(const CalDayInfo &info);
const char* cal_solar_term(const CalDayInfo &info);
int cal_days_in_month(int year, int month);
int cal_first_weekday(int year, int month);