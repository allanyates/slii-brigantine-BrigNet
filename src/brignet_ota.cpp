#ifdef ARDUINO
#include "brignet_ota.h"
#include <Update.h>
#include <esp_ota_ops.h>
#include <mbedtls/md.h>

// Keep a new image on trial until confirm(): a reset before then restores the old one
extern "C" bool verifyRollbackLater() { return true; }

namespace brigota {

constexpr uint32_t TIMEOUT_MS = 15000;
constexpr int      CHUNK      = 1460;

static config_t          cfg;
static volatile bool     busy;
static volatile uint8_t  progress;

bool    receiving(void) { return busy; }
uint8_t percent(void)   { return progress; }

void confirm(void) {
  static bool confirmed;
  if (!confirmed) {
    confirmed = true;
    esp_ota_mark_app_valid_cancel_rollback();
  }
}

// ESP.getSketchSize() verifies the whole image on every call, and two tasks doing that
// at once fail. Read once; C++ makes this thread safe
const image_t &runningImage(void) {
  static const image_t image = { ESP.getSketchSize(), ESP.getSketchMD5() };
  return image;
}

String sign(const char *key, const String &text) {
  uint8_t mac[32];
  char    hex[65];
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), (const uint8_t *)key, strlen(key),
                  (const uint8_t *)text.c_str(), text.length(), mac);
  for (uint8_t i = 0; i < 32; i++) {
    snprintf(hex + 2 * i, 3, "%02x", mac[i]);
  }
  return String(hex);
}

String readLine(WiFiClient &client) {
  uint32_t start = millis();
  while (!client.available()) {
    if (!client.connected() || ((millis() - start) >= TIMEOUT_MS)) {
      return String();
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  client.setTimeout(TIMEOUT_MS);
  String line = client.readStringUntil('\n');
  line.trim();
  return line;
}

static bool allowed(void) { return !cfg.allowed || cfg.allowed(); }

// NULL when the master was only asking what is running
static const char *receive(WiFiClient &client) {

  static uint8_t buffer[CHUNK];
  char           nonce[17], md5[33], signature[65];
  unsigned long  size;

  snprintf(nonce, sizeof(nonce), "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
  static char status[500];
  status[0] = 0;
  if (cfg.status) {
    cfg.status(status, sizeof(status));
  }
  client.printf("BRIG1 %s %s %s %s\n", nonce, runningImage().md5.c_str(), cfg.marker, status);

  String header = readLine(client);
  if (!header.length()) {
    return NULL;
  }
  char target[12] = "";                     // Empty: for this device
  if ((sscanf(header.c_str(), "%lu %32s %64s %11s", &size, md5, signature, target) < 3) ||
      (sign(cfg.key, String(nonce) + size + md5 + target) != signature)) {
    return "ERR not authorised";
  }
  if (!allowed()) {
    return "ERR busy: alarm active";
  }
  const bool stage = !strcmp(target, "station");
  if (stage ? (!cfg.stageBegin || !cfg.stageBegin(size, md5)) : (!Update.begin(size) || !Update.setMD5(md5))) {
    return "ERR no room: partition table?";
  }

  busy     = true;
  progress = 0;
  if (cfg.started) {
    cfg.started();
  }
  client.print("GO\n");

  uint32_t received = 0;
  uint32_t lastData = millis();
  while ((received < size) && ((millis() - lastData) < TIMEOUT_MS) && allowed()) {
    int n = client.available();
    if (n > 0) {
      n = client.read(buffer, min((uint32_t)min(n, CHUNK), (uint32_t)(size - received)));
      if ((n <= 0) || (stage ? !cfg.stageWrite(buffer, n) : (Update.write(buffer, n) != (size_t)n))) {
        break;
      }
      received += n;
      lastData  = millis();
      progress  = (uint64_t)received * 100 / size;
    }
    else if (!client.connected()) {
      break;
    }
    else {
      vTaskDelay(1);
    }
  }

  if ((received != size) || !allowed() || (stage ? !cfg.stageEnd() : !Update.end())) {     // Both verify the MD5
    if (!stage) {
      Update.abort();
    }
    return "ERR transfer failed";
  }
  return stage ? "STAGED" : "OK";

}

static void listenerTask(void *) {

  WiFiServer server(PORT);
  bool       listening = false;

  for (;;) {
    if (WiFi.status() == WL_CONNECTED) {
      if (!listening) {
        server.begin();
        listening = true;
      }
      WiFiClient client = server.accept();
      if (client && (client.remoteIP() == WiFi.gatewayIP())) {      // Only the Clock Master
        const char *reply = receive(client);
        if (reply) {
          const bool staged = !strcmp(reply, "STAGED");   // Nothing to restart
          if (staged) {
            reply = "OK";
          }
          client.printf("%s\n", reply);
          client.flush();
          if (cfg.finished) {
            cfg.finished(reply);
          }
          vTaskDelay(pdMS_TO_TICKS(500));
          if (!staged && !strcmp(reply, "OK")) {
            client.stop();
            ESP.restart();
          }
          busy = false;
        }
        client.stop();
      }
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }

}

bool listen(const config_t &config) {
  cfg = config;
  return xTaskCreatePinnedToCore(listenerTask, "OtaListen", 8192, NULL, 1, NULL, 1) == pdPASS;
}

}
#endif
