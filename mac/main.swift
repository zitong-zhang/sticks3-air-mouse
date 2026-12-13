import Foundation

let arguments = Array(CommandLine.arguments.dropFirst())
if arguments == ["--selftest"] {
    var lines = LineFramer()
    let line = #"{"t":"app","v":"mouse"}"#
    let frames = chunks(line, 7).flatMap { lines.feed($0) }
    guard frames == [line], decode(line) == .app("mouse"), testMouse() else { exit(1) }
    print("Mouse tests passed")
    exit(0)
}
if arguments.count == 2, arguments.first == "--bind", let id = UUID(uuidString: arguments[1]) {
    let file = MacPointer.binding
    try FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
    try id.uuidString.write(to: file, atomically: true, encoding: .utf8)
    print("绑定已保存，请重新启动 sticks3-mouse")
    exit(0)
}
guard arguments.isEmpty else {
    print("Usage: sticks3-mouse [--selftest | --bind DEVICE-UUID]")
    exit(2)
}

let central = Central()
let pointer = MacPointer()
var session = MouseSession()

func refresh() {
    guard central.isReady, session.waiting else { return }
    let bound = pointer.bound(to: central.deviceID)
    if let status = session.refresh(bound: bound, permitted: bound && pointer.permitted()) {
        central.send(encode(.mouseStatus(status)))
    }
}

central.onReady = {
    guard let id = central.deviceID else { return }
    central.send(#"{"t":"mouse_id","v":"\#(id)"}"#)
    refresh()
}
central.onLost = { session.changePage(nil) }
central.onMessage = { message in
    switch message {
    case .app(let page):
        session.changePage(page)
    case .mouseReady:
        session.request()
        refresh()
    case .mouse(let command):
        if central.isReady && session.active { pointer.post(command) }
    default: break
    }
}
let timer = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { _ in refresh() }
RunLoop.main.run()
