#pragma once

#include <Arduino.h>
#include "system_tasks.h"

namespace SynologyTask {
    bool start(SystemDeps& deps);
    void refresh_all();
}
