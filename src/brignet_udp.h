// ESP32 transport. One task owns the socket: send() may be called from any task, and
// handlers run in that task (not in the network stack's callback).
#pragma once
#ifdef ARDUINO
#include <Arduino.h>
#include <IPAddress.h>
#include "brignet_link.h"

namespace brignet {

typedef bool (*MessageHandler)(const msgData_t& msg, IPAddress from);
typedef void (*ResultHandler)(msgType_t type, SendResult result);

bool begin(MessageHandler onMessage, ResultHandler onResult, uint32_t stackBytes = 8192);
bool send(const msgData_t& msg);        // queued; false if the queue is full
bool controllerOnline();
TaskHandle_t taskHandle();           // for stack monitoring

}  // namespace brignet
#endif
