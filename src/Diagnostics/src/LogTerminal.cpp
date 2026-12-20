#ifdef _MSC_VER
// Disable warning C4127: conditional expression is constant, libfmt has some code that triggers this warning.
#pragma warning(disable : 4127)
// Disable warning C4702: unreachable code, libfmt again!
#pragma warning(disable : 4702)
#endif

#include "OpenLoco/Diagnostics/LogTerminal.h"
#include <LogLevel.h>
#include <OpenLoco/Platform/Platform.h>
#include <chrono>
#include <cstdio>
#include <fmt/base.h>
#include <fmt/chrono.h>
#include <fmt/color.h>
#include <fmt/format.h>
#include <string>
#include <string_view>

namespace OpenLoco::Diagnostics::Logging
{
    static constexpr auto kColourInfo = fmt::fg(fmt::color::light_gray);
    static constexpr auto kColourWarning = fmt::fg(fmt::color::yellow);
    static constexpr auto kColourError = fmt::fg(fmt::color::red);
    static constexpr auto kColourVerbose = fmt::fg(fmt::color::gray);

    LogTerminal::LogTerminal()
    {
        _vt100Enabled = Platform::enableVT100TerminalMode();
    }

    static FILE* getOutputStream(Level level)
    {
        switch (level)
        {
            case Level::info:
            case Level::warning:
            case Level::verbose:
                return stdout;
            case Level::error:
                return stderr;
            default:
                break;
        }
        return stdout;
    }

    static fmt::text_style getTextStyle(Level level)
    {
        fmt::text_style textStyle{};
        switch (level)
        {
            case Level::info:
                textStyle |= kColourInfo;
                break;
            case Level::warning:
                textStyle |= kColourWarning;
                break;
            case Level::error:
                textStyle |= kColourError;
                break;
            case Level::verbose:
                textStyle |= kColourVerbose;
                break;
            default:
                break;
        }
        return textStyle;
    }

    void LogTerminal::print(Level level, std::string_view message)
    {
        if (!passesLevelFilter(level))
        {
            return;
        }

        std::string timestamp;
        if (getWriteTimestamps())
        {
            auto now = std::chrono::system_clock::now();
            timestamp = fmt::format("[{:%Y-%m-%d %H:%M:%S}] ", std::chrono::floor<std::chrono::seconds>(now));
        }

        const int intendSize = getIntendSize();

        if (_vt100Enabled)
        {
            fmt::print(getOutputStream(level), getTextStyle(level), "{}{:>{}}\n", timestamp, message, intendSize);
        }
        else
        {
            fmt::print(getOutputStream(level), "{}{}{:<{}}\n", timestamp, getLevelPrefix(level), message, intendSize);
        }
    }

}
