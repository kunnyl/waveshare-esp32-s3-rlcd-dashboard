#pragma once

#include <Arduino.h>

struct LunarDate {
    int year;
    int month;
    int day;
    bool isLeapMonth;
    int ganZhiYear;
};

class Lunar {
public:
    static bool solarToLunar(int solarYear, int solarMonth, int solarDay, LunarDate& out);
    static void formatLunarStr(const LunarDate& lunar, char* buf, size_t bufSize);
    static void formatGanZhiStr(const LunarDate& lunar, char* buf, size_t bufSize);

private:
    static const uint32_t LUNAR_TABLE[];
    static const int TABLE_START_YEAR;
    static const int TABLE_END_YEAR;

    static uint32_t getLunarInfo(int year);
    static int getLeapMonth(int year);
    static int getLeapDays(int year);
    static int getMonthDays(int year, int month);
    static int getYearDays(int year);
    static int daysFromSolar1900(int year, int month, int day);
};