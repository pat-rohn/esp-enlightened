#ifndef SHT30_DECODE_H
#define SHT30_DECODE_H

#include <stdint.h>

namespace sht30
{
    // CRC-8 from the SHT3x datasheet: polynomial 0x31, initial value 0xFF.
    inline uint8_t crc8(const uint8_t *data, int length)
    {
        uint8_t crc = 0xFF;
        for (int i = 0; i < length; i++)
        {
            crc ^= data[i];
            for (int bit = 0; bit < 8; bit++)
            {
                crc = (crc & 0x80) != 0 ? static_cast<uint8_t>((crc << 1) ^ 0x31)
                                        : static_cast<uint8_t>(crc << 1);
            }
        }
        return crc;
    }

    // A measurement is temperature, CRC, humidity, CRC. False when either CRC
    // is wrong, so a disturbed read is dropped instead of reported.
    inline bool decode(const uint8_t data[6], double &temperature, double &humidity)
    {
        if (crc8(data, 2) != data[2] || crc8(data + 3, 2) != data[5])
        {
            return false;
        }
        temperature = -45.0 + 175.0 * ((data[0] << 8) | data[1]) / 65535.0;
        humidity = 100.0 * ((data[3] << 8) | data[4]) / 65535.0;
        return true;
    }
}

#endif
