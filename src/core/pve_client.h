#pragma once

#include <Arduino.h>
#include "data_context.h"
#include "../utils/config_store.h"

namespace PveClient {

enum class Result : uint8_t {
    Ok = 0,
    TokenInvalid,
    Offline,
    NotConfigured,
    ParseError,
};

bool configured(const DeviceConfig& cfg);
Result fetch(const DeviceConfig& cfg, DataContext::PveData& out, int* httpStatusOut = nullptr);
const char* resultName(Result result);

}
