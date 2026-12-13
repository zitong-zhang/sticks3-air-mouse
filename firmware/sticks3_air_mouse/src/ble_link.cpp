// StickS3 空中鼠标的 BLE 通知与接收队列。
#include "ble_link.h"

#include <NimBLEDevice.h>

#include <deque>
#include <mutex>
#include <utility>

#include "core/lineframer.h"

namespace {

constexpr const char* kServiceUuid = "3e903a07-5977-4192-b1d4-26e507d39a55";
constexpr const char* kTxUuid = "7c97314a-21f3-4aca-8652-c92ac7824df1";   // 设备到 Mac，通知
constexpr const char* kRxUuid = "b69a9f9c-8d94-4302-8920-277a23f67379";   // Mac 到设备，写入
constexpr const char* kFwVersion = "0.1.0";
constexpr uint16_t kMtu = 517;               // 向对方请求的 MTU。实际能用到多少，以协商结果为准
constexpr size_t kMaxQueuedLines = 16;       // 上层来不及处理时，最多先存这么多行
constexpr size_t kMaxQueuedParts = 64;       // 排队等着发的切片最多这么多（一片最多 514 字节，约 33KB）。
                                            // 放不下的整行不排，丢掉（dropped() 里计数）。连着送很多行的上层按回执掌握节奏，
                                            // 一次只排几行，正常用的时候到不了这个上限

std::function<void(std::string)> g_onLine;
std::function<void(bool)> g_onConn;
NimBLEServer* g_server = nullptr;
NimBLECharacteristic* g_tx = nullptr;
lineframer::LineFramer g_framer;             // 只在协议栈的任务里用

// 下面四样：协议栈的任务里写，主循环里读，所以用锁保护
std::mutex g_mutex;
std::deque<std::string> g_lines;
bool g_subscribed = false;                   // 对方订阅了通知，通知才送得到。没订阅之前发出去的都会丢
uint16_t g_mtu = 23;                         // 和对方协商出来的值。没连接时按协议规定的最小值算

bool g_reported = false;                     // 上一次告诉上层的连接状态，只在主循环里用

// 对上层来说的“已连接”：连上了，并且对方已经订阅了通知，也就是这时候发出去的东西才送得到。
// 连上之后到订阅之前有一秒左右的空档，这段时间里发给对方的通知会丢
bool readyLocked() { return g_subscribed; }

// 排着队等着发出去的切片。sendLine 会从主循环和协议栈的任务里同时被调（订阅成功的那一声回话就是后者），所以要锁
std::mutex g_sendMutex;
std::deque<std::string> g_out;
uint32_t g_dropped = 0;                       // 队列放不下，整行丢了几次（拿着 g_sendMutex 改，dropped() 里读）

// 把排着队的切片尽量发出去：交出去一片，拿掉一片。调用的人拿着 g_sendMutex
void drainLocked() {
    while (!g_out.empty()) {
        const std::string& part = g_out.front();
        if (!g_tx->notify(reinterpret_cast<const uint8_t*>(part.data()), part.size())) break;   // 主机栈排不下了：下回再发
        g_out.pop_front();
    }
}

void drain() {
    std::lock_guard<std::mutex> lock(g_sendMutex);
    drainLocked();
}

class ServerCallbacks : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, NimBLEConnInfo& connInfo) override {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_mtu = connInfo.getMTU();
  }

  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
    {
      std::lock_guard<std::mutex> lock(g_mutex);
      g_subscribed = false;
      g_mtu = 23;
    }
    {
      std::lock_guard<std::mutex> lock(g_sendMutex);
      g_out.clear();                        // 断了，排着队的发不出去了，也不该发了
    }
    NimBLEDevice::startAdvertising();       // 断开后重新广播
  }

  void onMTUChange(uint16_t mtu, NimBLEConnInfo&) override {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_mtu = mtu;
  }
};

class TxCallbacks : public NimBLECharacteristicCallbacks {
  // 问候消息留到对方订阅之后再发：刚连上就发的话，那边还没订阅，这一行会丢
  void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo& connInfo, uint16_t subValue) override {
    {
      std::lock_guard<std::mutex> lock(g_mutex);
      g_subscribed = subValue != 0;
      g_mtu = connInfo.getMTU();
    }
    if (subValue != 0) {
      ble_link::sendLine(std::string("{\"t\":\"hello\",\"fw\":\"") + kFwVersion + "\"}");
    }
  }
};

class RxCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* characteristic, NimBLEConnInfo&) override {
    std::string value = characteristic->getValue();
    for (auto& line : g_framer.feed(reinterpret_cast<const uint8_t*>(value.data()), value.size())) {
      std::lock_guard<std::mutex> lock(g_mutex);
      if (g_lines.size() < kMaxQueuedLines) g_lines.push_back(std::move(line));
    }
  }
};

ServerCallbacks g_serverCallbacks;
TxCallbacks g_txCallbacks;
RxCallbacks g_rxCallbacks;

}  // namespace

namespace ble_link {

void begin(const char* device_name, std::function<void(std::string)> on_line,
           std::function<void(bool)> on_conn) {
  g_onLine = std::move(on_line);
  g_onConn = std::move(on_conn);
  NimBLEDevice::init(device_name);
  NimBLEDevice::setMTU(kMtu);
  g_server = NimBLEDevice::createServer();
  g_server->setCallbacks(&g_serverCallbacks);
  NimBLEService* service = g_server->createService(kServiceUuid);
  g_tx = service->createCharacteristic(kTxUuid, NIMBLE_PROPERTY::NOTIFY);
  g_tx->setCallbacks(&g_txCallbacks);
  NimBLECharacteristic* rx = service->createCharacteristic(kRxUuid, NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE);
  rx->setCallbacks(&g_rxCallbacks);
  service->start();
  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  advertising->addServiceUUID(kServiceUuid);
  advertising->setName(device_name);
  advertising->enableScanResponse(true);     // 名字靠扫描响应带出去
  advertising->setDiscoverableMode(BLE_GAP_DISC_MODE_GEN);
  advertising->start();
}

bool connected() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return readyLocked();
}

void sendLine(const std::string& line) {
    uint16_t mtu;
    bool subscribed;
    {
      std::lock_guard<std::mutex> lock(g_mutex);
      mtu = g_mtu;
      subscribed = g_subscribed;
    }
    if (!g_tx || !subscribed) return;
    size_t payload = mtu > 23 ? mtu - 3 : 20;  // 每片要扣掉通知自己的 3 个字节
    {
      std::lock_guard<std::mutex> lock(g_sendMutex);
      std::vector<std::string> parts = lineframer::chunks(line, payload);
      if (g_out.size() + parts.size() > kMaxQueuedParts) {
        ++g_dropped;                     // 整行放不下就整行不排。只排前半行的话，对面会把这半行和下一行粘成一行，两行都坏
      } else {
        for (auto& part : parts) g_out.push_back(std::move(part));
      }
      drainLocked();
    }
}

bool busy() {
  std::lock_guard<std::mutex> lock(g_sendMutex);
  return !g_out.empty();
}

uint32_t dropped() {
  std::lock_guard<std::mutex> lock(g_sendMutex);
  return g_dropped;
}

void loop() {
  drain();                                   // 上一圈没发完的，接着发
  std::deque<std::string> lines;
  bool now;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    lines.swap(g_lines);
    now = readyLocked();
  }
  for (auto& line : lines) {
    if (g_onLine) g_onLine(line);
  }
  if (now != g_reported) {
    g_reported = now;
    if (g_onConn) g_onConn(now);
  }
}

}  // namespace ble_link
