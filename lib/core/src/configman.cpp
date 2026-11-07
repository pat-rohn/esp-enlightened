#include "configman.h"
#include "config_store.h"

namespace configman
{
    Configuration config = Configuration();

    // Handoff slot for config updates coming from the async web server task.
    // Web handlers stage a validated copy here; only loop() (applyStagedConfig)
    // may assign the global config or write flash, so readers in loop() never
    // see the config mutate under them.
    Configuration *stagedConfig = nullptr;

#ifdef ESP32
    portMUX_TYPE stagedConfigLock = portMUX_INITIALIZER_UNLOCKED;
#endif

    Configuration *exchangeStagedConfig(Configuration *replacement)
    {
#ifdef ESP32
        portENTER_CRITICAL(&stagedConfigLock);
#elif defined(ESP8266)
        noInterrupts();
#endif
        Configuration *previous = stagedConfig;
        stagedConfig = replacement;
#ifdef ESP32
        portEXIT_CRITICAL(&stagedConfigLock);
#elif defined(ESP8266)
        interrupts();
#endif
        return previous;
    }

    // Writes the full config (secrets included) to flash.
    bool persist(const Configuration *toStore)
    {
        const JsonDocument doc = configuration::toJson(toStore, /*revealSecrets=*/true);
        if (doc.overflowed())
        {
            Serial.println("Config not saved: out of memory");
            return false;
        }
        return configstore::writeJson(kPathToConfig, doc);
    }

    // Keeps an unreadable config.json before defaults overwrite it, so the
    // old settings can still be recovered by hand.
    void keepBadConfig()
    {
        if (configstore::rename(kPathToConfig, kPathToBadConfig))
        {
            Serial.printf("Kept the unreadable config as %s\n", kPathToBadConfig);
        }
    }

    int failedApplies = 0;
    unsigned long lastFailedApply = 0;

    void begin()
    {
        configstore::begin();
    }

    const Configuration& getConfig()
    {
        return config;
    }

    void setConfig(Configuration newConfig)
    {
        config = newConfig;
    }

    Configuration readConfig()
    {
        String configStr = configstore::read(kPathToConfig);
        if (configStr.length() <= 0)
        {
            Serial.println("No config was stored");
            auto defaultConf = Configuration();
            if (!saveConfig(&defaultConf))
            {
                Serial.println("Failed to read or create config...");
                return Configuration();
            }
            delay(500);
            Serial.println("Retry reading config...");
            return readConfig();
        }

        auto res = deserializeConfig(configStr.c_str());
        if (!res.first)
        {
            Serial.println("Well, store default then");
            keepBadConfig();
            auto defaultConf = Configuration();
            if (!saveConfig(&defaultConf))
            {
                Serial.println("Failed to save config, return default for now...");
                return Configuration();
            }
        }
        config = res.second;
        return getConfig();
    }

    String readConfigAsString()
    {
        Serial.println("readConfigAsString");
        auto configStr = configstore::read(kPathToConfig);
        auto res = deserializeConfig(configStr.c_str());
        if (configStr.isEmpty() || !res.first)
        {
            Configuration defaultConf = Configuration();
            Serial.print("Invalid config. write default.");
            if (!configStr.isEmpty())
            {
                keepBadConfig();
            }
            if (!saveConfig(&defaultConf))
            {
                Serial.print("Failed to write default.");
                return "{}";
            }
            delay(1000);
            return readConfigAsString();
        }
        return configuration::prettyPrintConfig(configStr.c_str());
    }

    bool saveConfig(const Configuration *newConfig)
    {
        Serial.println("Save config.");
        config = Configuration(newConfig);
        return persist(newConfig);
    }

    bool stageConfig(const char *configStr, String *serialized, String *error,
                     bool *restartRequired)
    {
        Serial.println("Stage config.");
        auto res = deserializeConfig(
            configStr, configuration::ParseMode::Strict, error);
        if (!res.first)
        {
            Serial.print("Invalid config.");
            return false;
        }
        if (restartRequired != nullptr)
        {
            *restartRequired = configuration::requiresRestart(config, res.second);
        }
        if (serialized != nullptr)
        {
            *serialized = configuration::serializeConfig(&res.second);
        }
        Configuration *fresh = new Configuration(&res.second);
        delete exchangeStagedConfig(fresh);
        return true;
    }

    bool applyStagedConfig()
    {
        if (failedApplies > 0 && millis() - lastFailedApply < kApplyRetryMs)
        {
            return false;
        }
        Configuration *pending = exchangeStagedConfig(nullptr);
        if (pending == nullptr)
        {
            return false;
        }
        if (!persist(pending))
        {
            ++failedApplies;
            lastFailedApply = millis();
            if (failedApplies < kApplyAttempts)
            {
                Serial.printf("Config not saved (attempt %d), trying again\n", failedApplies);
                // Put it back unless a newer one was staged meanwhile.
                Configuration *newer = exchangeStagedConfig(pending);
                if (newer != nullptr)
                {
                    delete exchangeStagedConfig(newer);
                }
                return false;
            }
            Serial.println("Config could not be saved; applied until the next restart");
        }
        failedApplies = 0;
        config = *pending;
        delete pending;
        return true;
    }

    bool hasStagedConfig()
    {
#ifdef ESP32
        portENTER_CRITICAL(&stagedConfigLock);
#elif defined(ESP8266)
        noInterrupts();
#endif
        const bool pending = stagedConfig != nullptr;
#ifdef ESP32
        portEXIT_CRITICAL(&stagedConfigLock);
#elif defined(ESP8266)
        interrupts();
#endif
        return pending;
    }

    std::pair<bool, Configuration> deserializeConfig(
        const char *configStr, configuration::ParseMode mode, String *error)
    {
        return configuration::deserializeConfig(configStr, config, mode, error);
    }

    SunriseSettings deserializeSunrise(const JsonDocument &doc)
    {
        return configuration::deserializeSunrise(doc.as<JsonVariantConst>());
    }
}
