// Framing, validation and delivery guarantees. No Arduino dependencies; single threaded.
//
//   state    (status, time, power, host, engine)  sent once, repeated by the application;
//                                                 stale and duplicate copies are dropped
//   events   (buzzer, activity log)               broadcast 3 times, delivered once
//   commands (fire command, reset, engine update) resent until acknowledged, executed once
#pragma once
#include <stddef.h>
#include "brignet_messages.h"

namespace brignet {

static const uint16_t MAGIC      = 0xB71C;
static const size_t   HEADER_LEN = 18;    // magic2 ver1 type1 len2 sender4 seq4 target4
static const size_t   MAX_PACKET = HEADER_LEN + sizeof(msgCtrlToDisp_t) + 4;

static const uint32_t COMMAND_RETRY_MS     = 150;
static const uint8_t  COMMAND_TRIES        = 12;     // gives up after about 1.8 s
static const uint32_t CONTROLLER_STALE_MS  = 5000;

enum SendResult { DELIVERED, FAILED };

class Link {
public:
  // ip 0 = broadcast. Returns false if the datagram could not be sent.
  typedef bool (*TxFn)(void* ctx, uint32_t ip, const uint8_t* data, size_t len);
  // Return true if the message was accepted; a command is only acknowledged then.
  typedef bool (*RxFn)(void* ctx, const msgData_t& msg, uint32_t fromIp);
  typedef void (*ResultFn)(void* ctx, msgType_t type, SendResult result);

  // bootId must be random per boot and non-zero: it identifies this run of the device
  void begin(uint32_t bootId, TxFn tx, RxFn rx, ResultFn result, void* ctx);
  void send(const msgData_t& msg, uint32_t now);
  void receive(const uint8_t* data, size_t len, uint32_t fromIp, uint32_t now);
  void tick(uint32_t now);
  bool controllerKnown(uint32_t now) const { return ctrlId_ && now - ctrlSeenMs_ < CONTROLLER_STALE_MS; }
  uint32_t rejected = 0;

private:
  struct Pending {
    bool     used = false;
    uint8_t  triesLeft = 0, buf[MAX_PACKET];
    uint16_t len = 0;
    uint32_t seq = 0, ip = 0, nextMs = 0;
    msgType_t type = MSG_TYPE_ACK;
    bool     reliable = false;
  };
  struct Seen { uint32_t sender = 0, seq = 0; uint8_t type = 0; };
  static const int PENDING = 8, SEEN = 48, STREAMS = 24;

  size_t encode(const msgData_t& msg, uint32_t seq, uint32_t target, uint8_t* out) const;
  bool   alreadySeen(uint32_t sender, uint32_t seq) const;
  void   remember(uint32_t sender, uint32_t seq);
  bool   newerState(uint32_t sender, uint8_t type, uint32_t seq);
  void   sendAck(uint32_t seq, uint32_t toSender, uint32_t ip);

  TxFn tx_ = nullptr; RxFn rx_ = nullptr; ResultFn result_ = nullptr; void* ctx_ = nullptr;
  uint32_t id_ = 0, seq_ = 0, ctrlId_ = 0, ctrlIp_ = 0, ctrlSeenMs_ = 0;
  Pending  pending_[PENDING];
  Seen     seen_[SEEN], stream_[STREAMS];
  int      seenNext_ = 0, streamNext_ = 0;
};

size_t   payloadLength(msgType_t type);             // 0 = not a network message
uint32_t crc32(const uint8_t* p, size_t n);

}  // namespace brignet
