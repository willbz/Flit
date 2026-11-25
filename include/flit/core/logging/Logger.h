#pragma once
#include <string>

namespace Flit
{
    void SetupLogging();
    void LogTrace(const std::string& msg);
    void LogInfo(const std::string& msg);
    void LogWarn(const std::string& msg);
    void LogError(const std::string& msg);
    void LogCritical(const std::string& msg);
}