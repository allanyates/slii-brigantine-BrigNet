#pragma once
// Firmware updates sent by the Clock Master over its access point
#include <Arduino.h>
#include <WiFi.h>

namespace brigota {

constexpr uint16_t PORT = 3333;

typedef struct {
  const char *marker;                       // "BRIG-IMAGE:<kind>": also identifies the image
  const char *key;                          // Shared with the Clock Master
  bool (*allowed)(void);                    // NULL: always. Also checked during a transfer
  void (*started)(void);                    // May be NULL
  void (*finished)(const char *result);     // "OK" or "ERR ...". May be NULL
  // Optional: hold an image for the fire stations instead of running it
  bool (*stageBegin)(uint32_t size, const char *md5);
  bool (*stageWrite)(const uint8_t *data, size_t n);
  bool (*stageEnd)(void);                   // Verify, then start distributing
  void (*status)(char *text, size_t size);  // Added to the greeting
} config_t;

bool    listen(const config_t &config);     // Receiver: call once
bool    receiving(void);
uint8_t percent(void);
void    confirm(void);                      // This image works: do not roll back

// Shared with the sender
typedef struct {
  uint32_t size;
  String   md5;
} image_t;

const image_t &runningImage(void);          // Read once: safe from any task
String sign(const char *key, const String &text);
String readLine(WiFiClient &client);        // Empty on timeout or close

}
