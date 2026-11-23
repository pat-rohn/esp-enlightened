

#ifndef CONFIGMAN_H
#define CONFIGMAN_H

#include <Arduino.h>
#include "domain/configuration.h"
#include "domain/configuration_codec.h"
#include "task_lock.h"

namespace configman
{
    // static const char kPathToConfig = "config.json";
    const char kPathToConfig[] = "/config.json";
    // Where an unreadable config.json is kept before defaults replace it.
    const char kPathToBadConfig[] = "/config.bad.json";
    using configuration::AlarmWeekday;
    using configuration::Configuration;
    using configuration::Light;
    using configuration::SunriseSettings;
    using configuration::WakeLightSettings;
    using configuration::Time;
    using configuration::weekday_t;
    using configuration::Monday;
    using configuration::Tuesday;
    using configuration::Wednesday;
    using configuration::Thursday;
    using configuration::Friday;
    using configuration::Saturday;
    using configuration::Sunday;

    // `generatedSensorID` replaces the default SensorID (e.g.
    // "EnlightenedDevice-1A2B3C"), so a new device gets a name of its own.
    void begin(const String &generatedSensorID = String());
    // The configuration a new device starts with.
    Configuration defaults();

    // Only loop() replaces the config, so loop() may read this freely. Any
    // other task (the web handlers) must hold a ReadLock while it uses the
    // reference, and must not call stageConfig() while holding it.
    const Configuration& getConfig();
    extern TaskMutex configMutex;
    class ReadLock
    {
    public:
        ReadLock() : m_Lock(configMutex) {}

    private:
        TaskLock m_Lock;
    };

    void setConfig(Configuration config);

    Configuration readConfig();
    bool saveConfig(const Configuration *config);
    // Validate and stage a config update from any task (e.g. async web
    // handlers). Optionally returns the serialized form of the staged config,
    // and on refusal the reason, for the HTTP layer to pass back to the client.
    // Parses strictly: this is untrusted input, unlike the stored config.
    // `restartRequired`, when given, reports whether the staged change needs a
    // restart to take effect, so the client is told rather than guessing.
    bool stageConfig(const char *configStr, String *serialized = nullptr,
                     String *error = nullptr, bool *restartRequired = nullptr);
    // Persist + apply a staged config. Must only be called from loop().
    // Returns true if a staged config was applied. If the file cannot be
    // written (out of memory, flash error) the config stays staged and is
    // tried again after kApplyRetryMs, up to kApplyAttempts times; after
    // that it is applied without being saved, so it lasts until a restart.
    bool applyStagedConfig();
    // True while a config waits to be saved; a restart should wait for it.
    bool hasStagedConfig();
    constexpr unsigned long kApplyRetryMs = 500;
    constexpr int kApplyAttempts = 10;

    // Lenient by default: used for the device's own stored configuration.
    std::pair<bool, Configuration> deserializeConfig(
        const char *configStr,
        configuration::ParseMode mode = configuration::ParseMode::Lenient,
        String *error = nullptr);
    SunriseSettings deserializeSunrise(const JsonDocument &doc);
    using configuration::deserializeDaySetting;
    using configuration::serializeConfig;
    using configuration::serializeDaySettings;
    using configuration::serializeSunrise;

}

#endif