#pragma once

#include <string>
#include "utils/config_store.h"

namespace portal_config {

struct ApplyResult {
    bool ok;
    const char* errorTitle;
    const char* errorBody;
    const char* stateText;
};

ApplyResult apply(const std::string& body, DeviceConfig& cfg);

} // namespace portal_config
