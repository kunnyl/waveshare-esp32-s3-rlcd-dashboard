#pragma once

#include "data_context.h"

class IPage {
public:
    virtual ~IPage() = default;
    virtual void render(const DataContext& ctx) = 0;
    virtual uint32_t refreshInterval() const = 0;
    virtual bool needsDataRefresh() const { return false; }
    virtual bool isMonitoringPage() const { return false; }
    virtual bool isPvePage() const { return false; }
};