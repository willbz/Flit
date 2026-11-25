#include "flit/core/logging/Logger.h"

#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>

namespace Flit
{
    static std::shared_ptr<spdlog::logger> s_Logger;

    void SetupLogging()
    {
        s_Logger = spdlog::stdout_color_mt("Core");
        s_Logger->set_level(spdlog::level::trace);
        s_Logger->set_pattern("[%T] [%^%l%$] [%n] %v");
    }

    void LogTrace(const std::string& msg) { if (!s_Logger) SetupLogging(); s_Logger->trace(msg); }
    void LogInfo(const std::string& msg) { if (!s_Logger) SetupLogging(); s_Logger->info(msg); }
    void LogWarn(const std::string& msg) { if (!s_Logger) SetupLogging(); s_Logger->warn(msg); }
    void LogError(const std::string& msg) { if (!s_Logger) SetupLogging(); s_Logger->error(msg); }
    void LogCritical(const std::string& msg) { if (!s_Logger) SetupLogging(); s_Logger->critical(msg); }
}
