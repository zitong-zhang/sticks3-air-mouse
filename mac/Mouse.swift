import Foundation

/// 蓝牙协议只接受这些动作。切换桌面对应哪些键由 Mac 决定。
public enum MouseCommand: Equatable {
    case move(Int, Int), scroll(Int), left, right, previous, next, windows, desktop, fn

    static func parse(_ obj: [String: Any]) -> MouseCommand? {
        guard let action = obj["v"] as? String,
              let x = obj["x"] as? Int, let y = obj["y"] as? Int,
              (-512...512).contains(x), (-512...512).contains(y) else { return nil }
        if action == "move" { return .move(x, y) }
        if action == "scroll" && x == 0 { return .scroll(y) }
        guard x == 0, y == 0 else { return nil }
        switch action {
        case "left": return .left
        case "right": return .right
        case "fn": return .fn
        case "previous": return .previous
        case "next": return .next
        case "desktop": return .desktop
        case "windows": return .windows
        default: return nil
        }
    }
}

public enum MouseStatus: String { case unpaired, permission, ready }

/// 每次切到鼠标页都要重新收到 mouse_ready。断线、切页即失效。
public struct MouseSession {
    public init() {}
    public private(set) var waiting = false
    public private(set) var status: MouseStatus?
    private var onPage = false
    public mutating func changePage(_ name: String?) {
        onPage = name == "mouse"
        waiting = false
        status = nil
    }
    public mutating func request() {
        waiting = onPage
        status = nil
    }
    public mutating func refresh(bound: Bool, permitted: Bool) -> MouseStatus? {
        guard waiting else { return nil }
        let next: MouseStatus = !bound ? .unpaired : permitted ? .ready : .permission
        guard status != next else { return nil }
        status = next
        return next
    }
    public var active: Bool { status == .ready && onPage && waiting }
}
