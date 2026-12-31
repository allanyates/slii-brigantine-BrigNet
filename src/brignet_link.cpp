#include "brignet_link.h"
#include <string.h>

namespace brignet {

static void put16(uint8_t* p, uint16_t v) { p[0] = v & 0xFF; p[1] = v >> 8; }
static void put32(uint8_t* p, uint32_t v) { put16(p, v & 0xFFFF); put16(p + 2, v >> 16); }
static uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t get32(const uint8_t* p) { return get16(p) | ((uint32_t)get16(p + 2) << 16); }

uint32_t crc32(const uint8_t* p, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  while (n--) {
    c ^= *p++;
    for (int i = 0; i < 8; i++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
  }
  return ~c;
}

size_t payloadLength(msgType_t t) {
  switch (t) {
    case MSG_TYPE_DTTM:                 return sizeof(msgDttm_t);
    case MSG_TYPE_POWER:                return sizeof(msgPower_t);
    case MSG_TYPE_HOSTINFO:             return sizeof(msgHostInfo_t);
    case MSG_TYPE_ACTIVITY:             return sizeof(msgActivity_t);
    case MSG_TYPE_BUZZER:               return sizeof(msgBuzzer_t);
    case MSG_TYPE_RESET:                return sizeof(msgReset_t);
    case MSG_TYPE_ENGINE:               return sizeof(msgEngine_t);
    case MSG_TYPE_ENGINE_UPDATE:        return sizeof(msgEngineUpd_t);
    case MSG_TYPE_FIRE_DISPLAY_STATUS:  return sizeof(msgCtrlToDisp_t);
    case MSG_TYPE_FIRE_DISPLAY_COMMAND: return sizeof(msgDispToCtrl_t);
    case MSG_TYPE_ACK:                  return sizeof(msgAck_t);
    default:                            return 0;
  }
}

static bool isCommand(msgType_t t) {
  return t == MSG_TYPE_FIRE_DISPLAY_COMMAND || t == MSG_TYPE_RESET || t == MSG_TYPE_ENGINE_UPDATE;
}
static bool isEvent(msgType_t t) { return t == MSG_TYPE_BUZZER || t == MSG_TYPE_ACTIVITY; }
static bool forController(msgType_t t) { return t == MSG_TYPE_FIRE_DISPLAY_COMMAND || t == MSG_TYPE_RESET; }

// A good CRC does not make a value safe to use as an array index or a C string
static bool sanitise(msgData_t& m) {
  switch (m.msgType) {
    case MSG_TYPE_DTTM:
      return (uint32_t)m.msgDttm.tzIdx < TZ_NONE && (uint32_t)m.msgDttm.dttmSource <= DTTM_SOURCE_NMEA;
    case MSG_TYPE_ACTIVITY:
      m.msgActivity.activityText[ACTIVITY_TEXT_LEN - 1] = 0;
      return true;
    case MSG_TYPE_HOSTINFO:
      m.msgHostInfo.ipStr[sizeof(m.msgHostInfo.ipStr) - 1] = 0;
      m.msgHostInfo.macStr[sizeof(m.msgHostInfo.macStr) - 1] = 0;
      m.msgHostInfo.hostName[sizeof(m.msgHostInfo.hostName) - 1] = 0;
      return true;
    case MSG_TYPE_BUZZER:        return (uint32_t)m.msgBuzzer.buzzerState <= BUZZER_OFF;
    case MSG_TYPE_ENGINE_UPDATE: return (uint32_t)m.msgEngineUpd.action <= UPDATE_HOUR_METER_GENERATOR;
    case MSG_TYPE_FIRE_DISPLAY_STATUS:
      for (int i = 0; i < NET_STATION_COUNT; i++)
        if ((uint32_t)m.msgCtrlToDisp.stationType[i] > 1) return false;
      return true;
    default: return true;
  }
}

void Link::begin(uint32_t bootId, TxFn tx, RxFn rx, ResultFn result, void* ctx) {
  id_ = bootId ? bootId : 1; tx_ = tx; rx_ = rx; result_ = result; ctx_ = ctx;
}

size_t Link::encode(const msgData_t& msg, uint32_t seq, uint32_t target, uint8_t* out) const {
  size_t len = payloadLength(msg.msgType);
  if (!len) return 0;
  put16(out, MAGIC);
  out[2] = BRIGNET_VERSION;
  out[3] = (uint8_t)msg.msgType;
  put16(out + 4, (uint16_t)len);
  put32(out + 6, id_);
  put32(out + 10, seq);
  put32(out + 14, target);
  memcpy(out + HEADER_LEN, (const uint8_t*)&msg + sizeof(msgType_t), len);
  put32(out + HEADER_LEN + len, crc32(out, HEADER_LEN + len));
  return HEADER_LEN + len + 4;
}

void Link::send(const msgData_t& msg, uint32_t now) {
  msgType_t t = msg.msgType;
  uint32_t seq = ++seq_;

  if (!isCommand(t) && !isEvent(t)) {
    uint8_t buf[MAX_PACKET];
    size_t n = encode(msg, seq, 0, buf);
    if (n) tx_(ctx_, 0, buf, n);
    return;
  }

  // Commands for the controller are addressed to its current boot, so a copy still
  // in flight after it restarts can never run a second time.
  uint32_t target = 0, ip = 0;
  if (forController(t)) {
    if (!controllerKnown(now)) { if (result_) result_(ctx_, t, FAILED); return; }
    target = ctrlId_;
    ip = ctrlIp_;
  }

  for (int i = 0; i < PENDING; i++) {
    Pending& p = pending_[i];
    if (p.used) continue;
    p.len = (uint16_t)encode(msg, seq, target, p.buf);
    if (!p.len) return;
    p.used = true; p.seq = seq; p.type = t; p.ip = ip;
    p.reliable = isCommand(t);
    p.triesLeft = p.reliable ? COMMAND_TRIES : 3;
    p.nextMs = now;
    tick(now);
    return;
  }
  if (isCommand(t) && result_) result_(ctx_, t, FAILED);   // queue full
}

void Link::tick(uint32_t now) {
  for (int i = 0; i < PENDING; i++) {
    Pending& p = pending_[i];
    if (!p.used || (int32_t)(now - p.nextMs) < 0) continue;
    if (p.triesLeft == 0) {
      p.used = false;
      if (p.reliable && result_) result_(ctx_, p.type, FAILED);
      continue;
    }
    // Commands alternate unicast (link-layer acknowledged) and broadcast, in case
    // the access point does not forward one of them
    bool unicast = p.reliable && p.ip && !(p.triesLeft & 1);
    tx_(ctx_, unicast ? p.ip : 0, p.buf, p.len);
    p.triesLeft--;
    if (p.reliable) p.nextMs = now + COMMAND_RETRY_MS;
    else {
      p.nextMs = now + (p.triesLeft == 2 ? 30 : 90);
      if (p.triesLeft == 0) p.used = false;
    }
  }
}

bool Link::alreadySeen(uint32_t sender, uint32_t seq) const {
  for (int i = 0; i < SEEN; i++)
    if (seen_[i].sender == sender && seen_[i].seq == seq) return true;
  return false;
}

void Link::remember(uint32_t sender, uint32_t seq) {
  seen_[seenNext_].sender = sender; seen_[seenNext_].seq = seq;
  seenNext_ = (seenNext_ + 1) % SEEN;
}

bool Link::newerState(uint32_t sender, uint8_t type, uint32_t seq) {
  for (int i = 0; i < STREAMS; i++) {
    Seen& s = stream_[i];
    if (s.sender == sender && s.type == type) {
      if ((int32_t)(seq - s.seq) <= 0) return false;
      s.seq = seq;
      return true;
    }
  }
  Seen& s = stream_[streamNext_];
  s.sender = sender; s.type = type; s.seq = seq;
  streamNext_ = (streamNext_ + 1) % STREAMS;
  return true;
}

void Link::sendAck(uint32_t seq, uint32_t toSender, uint32_t ip) {
  msgData_t ack;
  memset(&ack, 0, sizeof(ack));
  ack.msgType = MSG_TYPE_ACK;
  ack.msgAck.seq = seq;
  uint8_t buf[MAX_PACKET];
  size_t n = encode(ack, ++seq_, toSender, buf);
  tx_(ctx_, ip, buf, n);
  tx_(ctx_, 0, buf, n);
}

void Link::receive(const uint8_t* d, size_t len, uint32_t fromIp, uint32_t now) {
  if (len < HEADER_LEN + 4 || len > MAX_PACKET || get16(d) != MAGIC || d[2] != BRIGNET_VERSION) { rejected++; return; }
  msgType_t type = (msgType_t)d[3];
  size_t plen = get16(d + 4);
  if (!plen || plen != payloadLength(type) || len != HEADER_LEN + plen + 4 ||
      crc32(d, HEADER_LEN + plen) != get32(d + HEADER_LEN + plen)) { rejected++; return; }

  uint32_t sender = get32(d + 6), seq = get32(d + 10), target = get32(d + 14);
  if (sender == id_ || (target && target != id_)) return;

  msgData_t m;
  memset(&m, 0, sizeof(m));
  m.msgType = type;
  memcpy((uint8_t*)&m + sizeof(msgType_t), d + HEADER_LEN, plen);
  if (!sanitise(m)) { rejected++; return; }

  if (type == MSG_TYPE_ACK) {
    for (int i = 0; i < PENDING; i++) {
      Pending& p = pending_[i];
      if (p.used && p.reliable && p.seq == m.msgAck.seq) {
        p.used = false;
        if (result_) result_(ctx_, p.type, DELIVERED);
      }
    }
    return;
  }

  if (isCommand(type)) {
    if (alreadySeen(sender, seq)) { sendAck(seq, sender, fromIp); return; }  // our ack was lost
    if (rx_(ctx_, m, fromIp)) { remember(sender, seq); sendAck(seq, sender, fromIp); }
    return;
  }
  if (isEvent(type)) {
    if (alreadySeen(sender, seq)) return;
    remember(sender, seq);
  } else if (!newerState(sender, (uint8_t)type, seq)) {
    return;
  }
  if (type == MSG_TYPE_FIRE_DISPLAY_STATUS) { ctrlId_ = sender; ctrlIp_ = fromIp; ctrlSeenMs_ = now; }
  rx_(ctx_, m, fromIp);
}

}  // namespace brignet
