import CoreGraphics
import Foundation

/// 仅接受本机已绑定的 StickS3，切到鼠标页之后才向系统请求发送事件的权限。
final class MacPointer {
    private var requested = false
    static let binding = FileManager.default.homeDirectoryForCurrentUser
        .appendingPathComponent("Library/Application Support/sticks3-mouse/mouse-device")

    func bound(to id: String?) -> Bool {
        guard let id, let saved = try? String(contentsOf: Self.binding, encoding: .utf8) else { return false }
        return saved.trimmingCharacters(in: .whitespacesAndNewlines) == id
    }

    func permitted() -> Bool {
        if CGPreflightPostEventAccess() { return true }
        if !requested {
            requested = true
            log("空中鼠标：请在系统设置 → 隐私与安全性 → 辅助功能允许 sticks3-mouse")
            return CGRequestPostEventAccess()
        }
        return false
    }

    // 允许跨显示器，在所有屏幕之外时停在最近的屏幕边缘。
    static func clamp(_ p: CGPoint, to screens: [CGRect]) -> CGPoint {
        var best = p, distance = CGFloat.infinity
        for rect in screens {
            if rect.contains(p) { return p }
            let x = max(rect.minX, min(p.x, rect.maxX - 1))
            let y = max(rect.minY, min(p.y, rect.maxY - 1))
            let d = (x-p.x)*(x-p.x) + (y-p.y)*(y-p.y)
            if d < distance { best = CGPoint(x: x, y: y); distance = d }
        }
        return best
    }

    private func screens() -> [CGRect] {
        var ids = [CGDirectDisplayID](repeating: 0, count: 16)
        var count: UInt32 = 0
        guard CGGetActiveDisplayList(UInt32(ids.count), &ids, &count) == .success else {
            return [CGDisplayBounds(CGMainDisplayID())]
        }
        return ids.prefix(Int(count)).map { CGDisplayBounds($0) }
    }

    static func events(_ command: MouseCommand, at p: CGPoint, displays: [CGRect]) -> [CGEvent] {
        func shortcut(_ key: CGKeyCode, _ flags: CGEventFlags) -> [CGEvent] {
            guard let down = CGEvent(keyboardEventSource: nil, virtualKey: key, keyDown: true),
                  let up = CGEvent(keyboardEventSource: nil, virtualKey: key, keyDown: false) else { return [] }
            down.flags = flags
            up.flags = flags
            return [down, up]
        }
        switch command {
        case .move(let x, let y):
            let point = clamp(CGPoint(x: p.x + CGFloat(x), y: p.y + CGFloat(y)), to: displays)
            guard let move = CGEvent(mouseEventSource: nil, mouseType: .mouseMoved,
                                     mouseCursorPosition: point, mouseButton: .left) else { return [] }
            move.setIntegerValueField(.mouseEventDeltaX, value: Int64(point.x - p.x))
            move.setIntegerValueField(.mouseEventDeltaY, value: Int64(point.y - p.y))
            return [move]
        case .left, .right:
            let left = command == .left
            let button: CGMouseButton = left ? .left : .right
            guard let down = CGEvent(mouseEventSource: nil, mouseType: left ? .leftMouseDown : .rightMouseDown,
                                     mouseCursorPosition: p, mouseButton: button),
                  let up = CGEvent(mouseEventSource: nil, mouseType: left ? .leftMouseUp : .rightMouseUp,
                                   mouseCursorPosition: p, mouseButton: button) else { return [] }
            for event in [down, up] {
                event.setIntegerValueField(.mouseEventClickState, value: 1)
                event.flags = []
            }
            return [down, up]
        case .scroll(let pixels):
            guard let scroll = CGEvent(scrollWheelEvent2Source: nil, units: .pixel, wheelCount: 1,
                                       wheel1: Int32(pixels), wheel2: 0, wheel3: 0) else { return [] }
            scroll.flags = []
            return [scroll]
        case .previous: return shortcut(123, [.maskControl, .maskSecondaryFn])
        case .next: return shortcut(124, [.maskControl, .maskSecondaryFn])
        case .windows: return shortcut(126, [.maskControl, .maskSecondaryFn])
        case .desktop: return shortcut(103, .maskSecondaryFn)   // F11
        case .fn:
            // Fn 是修饰键。两次 flagsChanged 分别表示按下、松开。
            guard let down = CGEvent(keyboardEventSource: nil, virtualKey: 63, keyDown: true),
                  let up = CGEvent(keyboardEventSource: nil, virtualKey: 63, keyDown: false) else { return [] }
            down.type = .flagsChanged
            down.flags = .maskSecondaryFn
            up.type = .flagsChanged
            up.flags = []
            return [down, up]
        }
    }

    func post(_ command: MouseCommand) {
        guard let p = CGEvent(source: nil)?.location else { return }
        let displays: [CGRect]
        if case .move = command { displays = screens() } else { displays = [] }
        for event in Self.events(command, at: p, displays: displays) { event.post(tap: .cghidEventTap) }
    }
}

// 只构造事件，不向桌面投递，不请求权限。
func testMouse() -> Bool {
    var ok = true
    func check(_ valid: Bool, _ name: String) {
        if !valid { print("FAIL mouse \(name)"); ok = false }
    }
    let commands: [(String, MouseCommand)] = [
        ("left", .left), ("right", .right), ("windows", .windows), ("desktop", .desktop),
        ("previous", .previous), ("next", .next), ("fn", .fn)
    ]
    for (name, cmd) in commands {
        check(decode(#"{"t":"mouse","v":"\#(name)","x":0,"y":0}"#) == .mouse(cmd), name)
    }
    check(decode(#"{"t":"mouse","v":"move","x":1,"y":-4}"#) == .mouse(.move(1, -4)), "位移")
    check(decode(#"{"t":"mouse","v":"scroll","x":0,"y":-8}"#) == .mouse(.scroll(-8)), "滚动")
    check(decode(#"{"t":"mouse","v":"move","x":0,"y":99999}"#) == .unknown("mouse"), "超范围")
    check(decode(#"{"t":"mouse","v":"bad","x":0,"y":0}"#) == .unknown("mouse"), "未知动作")
    check(decode(#"{"t":"mouse","v":"fn","x":1,"y":0}"#) == .unknown("mouse"), "拒绝带位移的 Fn")
    check(decode(#"{"t":"mouse_ready"}"#) == .mouseReady, "设备就绪")
    check(decode(encode(.mouseStatus(.permission))) == .mouseStatus(.permission), "授权状态")
    var s = MouseSession()
    s.changePage("info")
    s.request()
    check(s.refresh(bound: true, permitted: true) == nil && !s.active, "信息页禁用")
    s.changePage("mouse")
    check(!s.active, "等进入")
    s.request()
    check(s.refresh(bound: false, permitted: true) == .unpaired && !s.active, "未绑定")
    check(s.refresh(bound: true, permitted: false) == .permission && !s.active, "未授权")
    check(s.refresh(bound: true, permitted: true) == .ready && s.active, "可用")
    check(s.refresh(bound: true, permitted: true) == nil && s.active, "不重复通知")
    s.changePage(nil)
    check(!s.active && s.status == nil, "断线")
    let displays = [CGRect(x: -200, y: 0, width: 200, height: 300), CGRect(x: 0, y: 0, width: 400, height: 400)]
    func events(_ cmd: MouseCommand) -> [CGEvent] {
        MacPointer.events(cmd, at: CGPoint(x: 30, y: 90), displays: displays)
    }
    check(events(.move(-50, 20)).first?.location == CGPoint(x: -20, y: 110), "跨屏")
    check(events(.move(500, -300)).first?.location == CGPoint(x: 399, y: 0), "边界")
    check(events(.scroll(-8)).first?.type == .scrollWheel, "滚轮")
    check(events(.left).map { $0.type } == [.leftMouseDown, .leftMouseUp], "左击")
    check(events(.right).map { $0.type } == [.rightMouseDown, .rightMouseUp], "右击")
    let fn = events(.fn)
    check(fn.map { $0.type } == [.flagsChanged, .flagsChanged] &&
          fn.allSatisfy { $0.getIntegerValueField(.keyboardEventKeycode) == 63 } &&
          fn.map { $0.flags } == [.maskSecondaryFn, []], "Fn 按下后松开")
    for (cmd, code) in [(MouseCommand.previous, 123), (.next, 124), (.windows, 126), (.desktop, 103)] {
        let pair = events(cmd)
        check(pair.map { $0.type } == [.keyDown, .keyUp] &&
              pair.allSatisfy { $0.getIntegerValueField(.keyboardEventKeycode) == Int64(code) &&
                  $0.flags.contains(.maskControl) == (cmd != .desktop) }, "桌面快捷键")
    }
    return ok
}
