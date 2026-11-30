#define OPENCDM_LOGGER_BUILD
#include "OpenCDMLogger.h"

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <mutex>
#include <cstdarg>

namespace OpenCDMLogging {
namespace Logging {
namespace {

// Fixed configuration file path; the level can also be set via RDK_ADAPTER_LOGGING_LEVEL environment variable
const char kDefaultConfigPath[] = "/opt/rdk_adapter_logging.conf";

const int kDefaultLevel = Logging::WARNING;  // Default: WARNING (L2) and ERROR (L1) only
std::once_flag gInitialization;
std::mutex gOutputMutex;
std::atomic<int> gLogLevel{kDefaultLevel};

bool ParseLevel(const char* text)
{
    while (std::isspace(static_cast<unsigned char>(*text)) != 0) {
        ++text;
    }
    if (std::strncmp(text, "level=", 6) == 0) {
        text += 6;
    }

    char value[16];
    std::strncpy(value, text, sizeof(value) - 1);
    value[sizeof(value) - 1] = '\0';
    char* end = value + std::strlen(value);
    while ((end > value) && (std::isspace(static_cast<unsigned char>(end[-1])) != 0)) {
        *--end = '\0';
    }

    if ((std::strcmp(value, "ERROR") == 0) || (std::strcmp(value, "error") == 0) || (std::strcmp(value, "1") == 0)) {
        gLogLevel = Logging::ERROR;
    } else if ((std::strcmp(value, "WARNING") == 0) || (std::strcmp(value, "warning") == 0) || (std::strcmp(value, "2") == 0)) {
        gLogLevel = Logging::WARNING;
    } else if ((std::strcmp(value, "DEBUG") == 0) || (std::strcmp(value, "debug") == 0) || (std::strcmp(value, "3") == 0)) {
        gLogLevel = Logging::DEBUG;
    } else if ((std::strcmp(value, "INFO") == 0) || (std::strcmp(value, "info") == 0) || (std::strcmp(value, "4") == 0)) {
        gLogLevel = Logging::INFO;
    } else {
        return false;
    }
    return true;
}

void WarnIfVerboseLoggingEnabled(const char* source)
{
    const int level = gLogLevel.load();
    if (level >= Logging::DEBUG) {
        const char* levelName = (level == Logging::DEBUG) ? "DEBUG" : "INFO";
        std::fprintf(stderr, "[OpenCDM][warn] %s logging enabled via %s; this may generate a high volume of logs.\n",
            levelName, source);
        std::fflush(stderr);
    }
}

void LoadConfiguration()
{
    const char* env_level = std::getenv("RDK_ADAPTER_LOGGING_LEVEL");
    if ((env_level != nullptr) && ParseLevel(env_level)) {
        WarnIfVerboseLoggingEnabled("RDK_ADAPTER_LOGGING_LEVEL environment variable");
        return;
    }

    FILE* config = std::fopen(kDefaultConfigPath, "r");
    if (config == nullptr) {
        return;
    }

    char line[128];
    while (std::fgets(line, sizeof(line), config) != nullptr) {
        if (ParseLevel(line)) {
            break;
        }
    }

    std::fclose(config);
    WarnIfVerboseLoggingEnabled(kDefaultConfigPath);
}

} // namespace

void Initialize()
{
    std::call_once(gInitialization, LoadConfiguration);
}

void Write(const int level, const char* format, ...)
{
    Initialize();
    if ((format == nullptr) || (level > gLogLevel)) {
        return;
    }

    char message[1024];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(message, sizeof(message), format, arguments);
    va_end(arguments);

    const char* levelStr = "unknown";
    switch (level) {
        case ERROR:
            levelStr = "err";
            break;
        case WARNING:
            levelStr = "warn";
            break;
        case DEBUG:
            levelStr = "debug";
            break;
        case INFO:
            levelStr = "info";
            break;
    }

    std::lock_guard<std::mutex> lock(gOutputMutex);
    std::fprintf(stderr, "[OpenCDM][%s] %s\n", levelStr, message);
}

void SetLogLevel(const int level)
{
    // Load the configuration first so it cannot overwrite this override later
    Initialize();
    if (level >= Logging::ERROR && level <= Logging::INFO) {
        gLogLevel = level;
        const char* levelStr = "unknown";
        switch (level) {
            case ERROR:
                levelStr = "err";
                break;
            case WARNING:
                levelStr = "warn";
                break;
            case DEBUG:
                levelStr = "debug";
                break;
            case INFO:
                levelStr = "info";
                break;
        }
        std::fprintf(stderr, "[OpenCDM][%s] Log level changed to %s\n", levelStr, levelStr);
    }
}

int GetLogLevel()
{
    Initialize();
    return gLogLevel;
}

} // namespace Logging
} // namespace OpenCDMLogging
