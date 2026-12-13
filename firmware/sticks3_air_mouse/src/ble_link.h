#pragma once
#include <functional>
#include <string>
namespace ble_link {
// on_line：收到 Mac 发来的一行。
// on_conn：参数为 true 表示可以收发了（连上了，并且对方已经订阅了通知），false 表示断开了。
// 这两个回调都在 loop() 里被调用，也就是在主循环里
void begin(const char* device_name, std::function<void(std::string line)> on_line,
           std::function<void(bool connected)> on_conn);
bool connected();
// 自动分片，排着队发：发是异步的，一行可以很长。还没连上或者对方没订阅时，什么也不发。
// 协议栈暂时排不下的下一圈 loop() 接着发。交出去很快，送出去却慢（链路每秒 30KB 上下）：连着送很多行要靠对面的
// 回执掌握节奏，一回排太多会占光内部内存、把队列排满（见 ble_link.cpp 开头）
void sendLine(const std::string& line);
bool busy();                              // 队列里还有没交出去的。交出去的不算在里面
uint32_t dropped();                       // 队列放不下，整行丢了几次。应当一直是 0
void loop();                              // 在 Arduino 的 loop() 里调用
}
