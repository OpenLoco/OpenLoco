#ifdef _MSC_VER
// Disable warning C4127: conditional expression is constant, libfmt has some code that triggers this warning.
#pragma warning(disable : 4127)
// Disable warning C4702: unreachable code, libfmt again!
#pragma warning(disable : 4702)
#endif

#include "Logging.h"
#include "LogSink.h"
#include "LogTerminal.h"
#include <LogLevel.h>
#include <algorithm>
#include <memory>
#include <string_view>
#include <vector>

namespace OpenLoco::Diagnostics::Logging
{
    static std::vector<std::shared_ptr<LogSink>> _sinks;

    namespace Detail
    {

        void print(Level level, std::string_view message)
        {
            static LogTerminal _logTerminal;

            if (_sinks.empty())
            {
                _logTerminal.print(level, message);
                return;
            }

            for (auto& sink : _sinks)
            {
                if (!sink->passesLevelFilter(level))
                {
                    continue;
                }

                sink->print(level, message);
            }
        }

        bool passesLevelFilter(Level level)
        {
            if (_sinks.empty())
            {
                return true;
            }

            for (auto& sink : _sinks)
            {
                if (sink->passesLevelFilter(level))
                {
                    return true;
                }
            }

            return false;
        }

    }

    void installSink(const std::shared_ptr<LogSink>& sink)
    {
        _sinks.push_back(sink);
    }

    void removeSink(const std::shared_ptr<LogSink>& sink)
    {
        auto it = std::find(_sinks.begin(), _sinks.end(), sink);
        if (it != _sinks.end())
        {
            _sinks.erase(it);
        }
    }

    void incrementIntend()
    {
        for (auto& sink : _sinks)
        {
            sink->incrementIntendSize();
        }
    }

    void decrementIntend()
    {
        for (auto& sink : _sinks)
        {
            sink->decrementIntendSize();
        }
    }

    void enableLevel(Level level)
    {
        for (auto& sink : _sinks)
        {
            sink->enableLevel(level);
        }
    }

    void disableLevel(Level level)
    {
        for (auto& sink : _sinks)
        {
            sink->disableLevel(level);
        }
    }

}
