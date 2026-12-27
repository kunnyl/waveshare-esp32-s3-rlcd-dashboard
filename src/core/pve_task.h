#pragma once

#include <Arduino.h>
#include "system_tasks.h"

namespace PveTask {
    bool start(SystemDeps& deps);
    bool refresh_all();
}
