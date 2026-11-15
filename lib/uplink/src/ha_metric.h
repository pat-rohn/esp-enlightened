#ifndef HA_METRIC_H
#define HA_METRIC_H

#include <Arduino.h>

namespace ha_metric
{
    // How Home Assistant should treat a measurement: unit, device class and
    // state class of its MQTT discovery config. nullptr leaves a key out.
    struct Meta
    {
        const char *unit = nullptr;
        const char *deviceClass = nullptr;
        // "measurement" keeps mean/min/max per hour; "total_increasing" is a
        // counter whose hourly change Home Assistant sums and whose drop (a
        // device restart) starts a new cycle instead of counting as negative.
        const char *stateClass = "measurement";
    };

    inline Meta metaFor(const String &metric)
    {
        Meta meta;
        if (metric == "CO2")
        {
            meta.unit = "ppm";
            meta.deviceClass = "carbon_dioxide";
        }
        else if (metric.startsWith("Temperature"))
        {
            meta.unit = "°C";
            meta.deviceClass = "temperature";
        }
        else if (metric == "Humidity")
        {
            meta.unit = "%";
            meta.deviceClass = "humidity";
        }
        else if (metric == "Pressure")
        {
            meta.unit = "hPa";
            meta.deviceClass = "pressure";
        }
        else if (metric == "Rain")
        {
            meta.unit = "mm";
            meta.deviceClass = "precipitation";
            meta.stateClass = "total_increasing";
        }
        return meta;
    }
}

#endif
