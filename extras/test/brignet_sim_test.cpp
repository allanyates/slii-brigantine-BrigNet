// PC test, run from the BrigNet folder: g++ -std=c++11 -Isrc src/*.cpp extras/test/brignet_sim_test.cpp -o sim && ./sim
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "brignet_link.h"
using namespace brignet;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); exit(1);} } while (0)

struct Net;
struct Node { Net* net; uint32_t ip; Link link; int got[32] = {0}, ok = 0, fail = 0; bool accept = true; };
struct Pkt { uint32_t from, to; std::vector<uint8_t> d; };
struct Net {
  Node n[3]; std::vector<Pkt> air; uint32_t now = 1000; int lossPct = 0;
  static bool tx(void* c, uint32_t ip, const uint8_t* d, size_t len) {
    Node* s = (Node*)c; s->net->air.push_back({s->ip, ip, std::vector<uint8_t>(d, d + len)}); return true;
  }
  static bool rx(void* c, const msgData_t& m, uint32_t) { Node* s = (Node*)c; if (!s->accept) return false; s->got[m.msgType]++; return true; }
  static void res(void* c, msgType_t, SendResult r) { Node* s = (Node*)c; if (r == DELIVERED) s->ok++; else s->fail++; }
  void boot(int i, uint32_t id) { n[i] = Node(); n[i].net = this; n[i].ip = i + 1; n[i].link.begin(id, tx, rx, res, &n[i]); }
  Net() { for (int i = 0; i < 3; i++) boot(i, 100 + i); }
  void deliver() {
    while (!air.empty()) {
      std::vector<Pkt> q; q.swap(air);
      for (auto& p : q) for (auto& d : n)
        if (d.ip != p.from && (!p.to || p.to == d.ip) && rand() % 100 >= lossPct)
          d.link.receive(p.d.data(), p.d.size(), p.from, now);
    }
  }
  void run(int ms) { for (int t = 0; t < ms; t += 10) { now += 10; for (auto& d : n) d.link.tick(now); deliver(); } }
  void status(int i) { msgData_t m; memset(&m, 0, sizeof m); m.msgType = MSG_TYPE_FIRE_DISPLAY_STATUS; n[i].link.send(m, now); deliver(); }
  void send(int i, msgType_t t) { msgData_t m; memset(&m, 0, sizeof m); m.msgType = t; n[i].link.send(m, now); deliver(); }
};

int main() {
  srand(3);
  static Net x;                        // node 0 = controller, 1 and 2 = displays
  x.send(1, MSG_TYPE_FIRE_DISPLAY_COMMAND); CHECK(x.n[1].fail == 1);      // no controller: told at once
  x.status(0); CHECK(x.n[1].got[MSG_TYPE_FIRE_DISPLAY_STATUS] == 1);

  // 30% loss: every command runs exactly once and the sender hears about it
  x.lossPct = 30;
  for (int i = 0; i < 500; i++) {
    int before = x.n[0].got[MSG_TYPE_FIRE_DISPLAY_COMMAND];
    x.status(0); x.status(0);
    x.send(1, MSG_TYPE_FIRE_DISPLAY_COMMAND); x.run(2000);
    CHECK(x.n[0].got[MSG_TYPE_FIRE_DISPLAY_COMMAND] - before == 1);
  }
  printf("commands at 30%% loss: 500 run once each, %d confirmed, %d unconfirmed\n", x.n[1].ok, x.n[1].fail - 1);
  CHECK(x.n[1].ok >= 498);

  // events: never more than once
  int b = x.n[2].got[MSG_TYPE_BUZZER];
  for (int i = 0; i < 1000; i++) { x.send(1, MSG_TYPE_BUZZER); x.run(300); }
  int got = x.n[2].got[MSG_TYPE_BUZZER] - b;
  printf("events at 30%% loss: %d of 1000 delivered, no duplicates\n", got);
  CHECK(got <= 1000 && got > 950);

  // a command in flight across a controller reboot is not executed by the new boot
  x.lossPct = 0; x.status(0); x.boot(0, 999);
  x.send(1, MSG_TYPE_RESET); x.run(3000);
  CHECK(x.n[0].got[MSG_TYPE_RESET] == 0);

  // not acknowledged if the receiver has no use for it
  x.status(0); x.n[0].accept = false; int f = x.n[1].fail;
  x.send(1, MSG_TYPE_RESET); x.run(3000); CHECK(x.n[1].fail == f + 1); x.n[0].accept = true;

  // corruption, truncation and random junk are rejected
  x.status(0); x.send(1, MSG_TYPE_BUZZER);
  x.air.clear(); msgData_t m; memset(&m, 0, sizeof m); m.msgType = MSG_TYPE_BUZZER; x.n[1].link.send(m, x.now);
  Pkt p = x.air.at(0); x.air.clear(); int before = x.n[2].got[MSG_TYPE_BUZZER];
  for (size_t i = 0; i < p.d.size() * 8; i++) { auto c = p.d; c[i / 8] ^= 1 << (i % 8); x.n[2].link.receive(c.data(), c.size(), 2, x.now); }
  for (size_t l = 0; l < p.d.size(); l++) x.n[2].link.receive(p.d.data(), l, 2, x.now);
  for (int i = 0; i < 100000; i++) { uint8_t j[400]; size_t l = rand() % sizeof j; for (size_t k = 0; k < l; k++) j[k] = rand();
    x.n[2].link.receive(j, l, 9, x.now); }
  CHECK(x.n[2].got[MSG_TYPE_BUZZER] == before);
  printf("ALL PASSED\n");
  return 0;
}
