#ifdef ARDUINO
#include "brignet_udp.h"
#include <WiFi.h>
#include <AsyncUDP.h>
#include <esp_random.h>

namespace brignet {

struct RxPacket { uint32_t ip; uint16_t len; uint8_t data[MAX_PACKET]; };

static AsyncUDP      udp;
static Link          link;
static QueueHandle_t rxQueue, txQueue;
static MessageHandler messageHandler;
static ResultHandler  resultHandler;
static volatile bool  ctrlOnline;
static TaskHandle_t   netTaskHandle;

static bool apActive() { return (WiFi.getMode() & WIFI_MODE_AP) != 0; }

// The device with an access point talks only on it, never on the internet-side network
static bool transmit(void*, uint32_t ip, const uint8_t* data, size_t len) {
  if (!apActive() && WiFi.status() != WL_CONNECTED) return false;
  IPAddress to = ip ? IPAddress(ip) : (apActive() ? WiFi.softAPBroadcastIP() : WiFi.broadcastIP());
  return udp.writeTo(data, len, to, BRIGNET_PORT) == len;
}

static bool deliver(void*, const msgData_t& m, uint32_t ip) { return messageHandler(m, IPAddress(ip)); }
static void report(void*, msgType_t t, SendResult r) { if (resultHandler) resultHandler(t, r); }

static void onPacket(AsyncUDPPacket& packet) {
  if (packet.length() > MAX_PACKET) return;
  if (apActive()) {                       // ignore anything from the internet-side network
    uint32_t mask = (uint32_t)WiFi.softAPSubnetMask();
    if (((uint32_t)packet.remoteIP() & mask) != ((uint32_t)WiFi.softAPIP() & mask)) return;
  }
  RxPacket p;
  p.ip = (uint32_t)packet.remoteIP();
  p.len = packet.length();
  memcpy(p.data, packet.data(), p.len);
  xQueueSend(rxQueue, &p, 0);
}

static bool linkUp() { return apActive() || WiFi.status() == WL_CONNECTED; }

static bool ensureQueues() {             // lets the application send() before begin()
  if (!rxQueue) rxQueue = xQueueCreate(10, sizeof(RxPacket));
  if (!txQueue) txQueue = xQueueCreate(16, sizeof(msgData_t));
  return rxQueue && txQueue;
}

static void netTask(void*) {
  static RxPacket p;
  static msgData_t m;
  bool listening = false, wasUp = false;

  for (;;) {
    bool up = linkUp();
    if (up && !wasUp) WiFi.setSleep(false);   // power save delays and drops broadcasts
    wasUp = up;
    if (up && !listening && udp.listen(BRIGNET_PORT)) {
      udp.onPacket(onPacket);
      listening = true;
    }
    if (xQueueReceive(rxQueue, &p, pdMS_TO_TICKS(10))) {
      do { link.receive(p.data, p.len, p.ip, millis()); } while (xQueueReceive(rxQueue, &p, 0));
    }
    while (up && xQueueReceive(txQueue, &m, 0)) link.send(m, millis());   // held until the link is up
    link.tick(millis());
    ctrlOnline = link.controllerKnown(millis());
  }
}

bool begin(MessageHandler onMessage, ResultHandler onResult, uint32_t stackBytes) {
  messageHandler = onMessage;
  resultHandler  = onResult;
  if (!ensureQueues()) return false;
  link.begin(esp_random(), transmit, deliver, report, nullptr);
  return xTaskCreatePinnedToCore(netTask, "brignet", stackBytes, nullptr, 2, &netTaskHandle, 1) == pdPASS;
}

bool send(const msgData_t& msg) {
  bool command = msg.msgType == MSG_TYPE_FIRE_DISPLAY_COMMAND || msg.msgType == MSG_TYPE_RESET ||
                 msg.msgType == MSG_TYPE_ENGINE_UPDATE;
  if (command && !linkUp()) {            // never hold a button press to act on later
    if (resultHandler) resultHandler(msg.msgType, FAILED);
    return false;
  }
  return ensureQueues() && xQueueSend(txQueue, &msg, 0) == pdTRUE;
}
bool controllerOnline() { return ctrlOnline; }
TaskHandle_t taskHandle() { return netTaskHandle; }

}  // namespace brignet
#endif
