import Foundation

enum Message: Equatable {
    case app(String), mouseReady, mouse(MouseCommand), mouseStatus(MouseStatus), unknown(String)
}

struct LineFramer {
    var buf = Data()
    init() {}
    mutating func feed(_ data: Data) -> [String] {
        buf.append(data)
        var lines: [String] = []
        while let i = buf.firstIndex(of: 0x0A) {
            if i > buf.startIndex, let s = String(data: buf[buf.startIndex..<i], encoding: .utf8) { lines.append(s) }
            buf.removeSubrange(buf.startIndex...i)
        }
        if buf.count > 65536 { buf.removeAll() }              // 一行可以很长（2026-12-06 从 8192 放大：量设备送的速度时一行 8.6KB，被整行丢掉了）
        return lines
    }
}

func decode(_ line: String) -> Message {
    guard let d = line.data(using: .utf8),
          let obj = (try? JSONSerialization.jsonObject(with: d)) as? [String: Any],
          let t = obj["t"] as? String else { return .unknown(line) }
    switch t {
    case "app": return .app(obj["v"] as? String ?? "")
    case "mouse_ready": return .mouseReady
    case "mouse": return MouseCommand.parse(obj).map(Message.mouse) ?? .unknown(t)
    case "mouse_status":
        guard let v = obj["v"] as? String, let status = MouseStatus(rawValue: v) else { return .unknown(t) }
        return .mouseStatus(status)
    default: return .unknown(t)
    }
}

func encode(_ message: Message) -> String {
    guard case .mouseStatus(let status) = message else { return "" }
    return #"{"t":"mouse_status","v":"\#(status.rawValue)"}"#
}

func chunks(_ line: String, _ size: Int) -> [Data] {
    let d = Data((line + "\n").utf8)
    return stride(from: 0, to: d.count, by: size).map { d[$0..<min($0 + size, d.count)] }
}
