#include "serial_console.h"

#include "configman.h"
#include "reset_history.h"

namespace serial_console
{
    namespace
    {
        // A full configuration is about 1.5 kB of JSON.
        constexpr size_t kMaxLine = 3072;
        String line;
        bool overflowed = false;

        void handle(String command, std::atomic<bool> *restartTriggered)
        {
            command.trim();
            if (command == "config")
            {
                Serial.println(configman::serializeConfig(&configman::getConfig()));
                return;
            }
            if (command.startsWith("config "))
            {
                String error;
                bool restartRequired = false;
                const String body = command.substring(7);
                if (!configman::stageConfig(body.c_str(), nullptr, &error, &restartRequired))
                {
                    Serial.printf("\nconfig refused: %s\n", error.c_str());
                    return;
                }
                Serial.printf("\nconfig saved%s\n",
                              restartRequired ? ", send 'restart' to apply it" : " and applied");
                return;
            }
            if (command == "resets")
            {
                reset_history::print(Serial);
                return;
            }
            if (command == "resets clear")
            {
                reset_history::clear();
                Serial.println("reset log cleared");
                return;
            }
            if (command == "restart")
            {
                Serial.println("restarting");
                if (restartTriggered != nullptr)
                {
                    restartTriggered->store(true);
                }
                return;
            }
            if (command.length() > 0)
            {
                Serial.println("commands: config | config {json} | resets | resets clear | restart");
            }
        }
    }

    void poll(std::atomic<bool> *restartTriggered)
    {
        while (Serial.available() > 0)
        {
            const char c = static_cast<char>(Serial.read());
            if (c == '\r')
            {
                continue;
            }
            if (c == '\n')
            {
                if (overflowed)
                {
                    Serial.println("line too long, ignored");
                }
                else
                {
                    handle(line, restartTriggered);
                }
                line = "";
                overflowed = false;
                continue;
            }
            if (line.length() >= kMaxLine)
            {
                overflowed = true;
                continue;
            }
            line += c;
        }
    }
}
