import CoreBluetooth
import Foundation

// 设备 sticks3-mouse 上的服务和两个特征。UUID 和固件 ble_link.cpp 里的一致
let serviceID = CBUUID(string: "3e903a07-5977-4192-b1d4-26e507d39a55")
let txID = CBUUID(string: "7c97314a-21f3-4aca-8652-c92ac7824df1")      // 设备到 Mac，通知
let rxID = CBUUID(string: "b69a9f9c-8d94-4302-8920-277a23f67379")      // Mac 到设备，写入

func log(_ text: String) {
    print("\(Date().formatted(date: .omitted, time: .standard))  \(text)")
    fflush(stdout)
}

func stateName(_ state: CBManagerState) -> String {
    switch state {
    case .poweredOn: return "已打开"
    case .poweredOff: return "关着"
    case .unauthorized: return "没有权限（系统设置 → 隐私与安全性 → 蓝牙）"
    case .unsupported: return "这台 Mac 不支持蓝牙"
    case .resetting: return "正在重置"
    default: return "状态未知"
    }
}

/// 找到 sticks3-mouse，连上，订阅它的通知。断开了就重新找
final class Central: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    private var manager: CBCentralManager!
    private var peripheral: CBPeripheral?
    private var tx: CBCharacteristic?
    private var rx: CBCharacteristic?
    private var framer = LineFramer()
    private var outgoing: [Data] = []           // 排着队等着写进设备的片段

    /// 连上并且订阅成功之后调用。每次重新连上都再调一次
    var onReady: (() -> Void)?
    /// 收到设备发来的一条消息
    var onMessage: ((Message) -> Void)?
    /// 断开了（或者连接失败）。之后会重新去找
    var onLost: (() -> Void)?

    /// 现在发过去的东西送得到吗：连上了，并且设备已经订阅好通知
    var deviceID: String? { peripheral?.identifier.uuidString }
    var isReady: Bool { tx?.isNotifying == true && rx != nil }

    override init() {
        super.init()
        // 一创建就会触发系统的蓝牙授权；--selftest 用不到蓝牙，不会走到这里
        manager = CBCentralManager(delegate: self, queue: nil)
    }

    /// 发一条消息。没连上的时候什么也不发，记一行日志
    func send(_ line: String) {
        let shown = line.count > 100 ? String(line.prefix(100)) + "…" : line
        guard let peripheral, rx != nil else {
            log("没发出去（设备没连上）：\(shown)")
            return
        }
        log("已发送 \(shown)")
        // 一个蓝牙包装不下就按能写的最大长度切片；设备那头按换行符重组
        let size = peripheral.maximumWriteValueLength(for: .withoutResponse)
        outgoing.append(contentsOf: chunks(line, size))
        flush()
    }

    /// 把排着队的片段尽量写进去。不用响应的写在系统里排队的数量有限，写满了再写会丢，
    /// 所以每次先问一句能不能写，不能写就等着，系统腾出地方来会调 peripheralIsReady
    private func flush() {
        guard let peripheral, let rx else { return }
        while !outgoing.isEmpty && peripheral.canSendWriteWithoutResponse {
            peripheral.writeValue(outgoing.removeFirst(), for: rx, type: .withoutResponse)
        }
    }

    private func resumeScan() {
        onLost?()
        tx = nil
        rx = nil
        framer = LineFramer()
        outgoing.removeAll()                    // 过期的消息不补发
        peripheral = nil
        if manager.state == .poweredOn {
            log("开始找 sticks3-mouse")
            manager.scanForPeripherals(withServices: [serviceID])
        }
    }

    // MARK: - CBCentralManagerDelegate

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        log("蓝牙：\(stateName(central.state))")
        switch central.state {
        case .poweredOn:
            resumeScan()
        case .unauthorized, .unsupported:
            resumeScan()
            log("      ↑ 先等着。在“系统设置 → 隐私与安全性 → 蓝牙”里允许之后，会自动接着跑")
        default:
            resumeScan()
        }
    }

    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                        advertisementData: [String: Any], rssi RSSI: NSNumber) {
        let name = advertisementData[CBAdvertisementDataLocalNameKey] as? String ?? peripheral.name ?? "(没报名字)"
        log("找到了 \(name)，信号 \(RSSI) dBm")
        central.stopScan()
        self.peripheral = peripheral
        central.connect(peripheral)
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        log("已连接")
        peripheral.delegate = self
        peripheral.discoverServices([serviceID])
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        log("连接失败\(error.map { "：\($0)" } ?? "")")
        resumeScan()
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        log("断开了\(error.map { "：\($0.localizedDescription)" } ?? "")")
        resumeScan()
    }

    // MARK: - CBPeripheralDelegate

    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        for service in peripheral.services ?? [] where service.uuid == serviceID {
            peripheral.discoverCharacteristics([txID, rxID], for: service)
        }
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        for characteristic in service.characteristics ?? [] {
            if characteristic.uuid == txID { tx = characteristic }
            if characteristic.uuid == rxID { rx = characteristic }
        }
        guard let tx else {
            log("设备上没找到发通知的那个特征")
            return
        }
        peripheral.setNotifyValue(true, for: tx)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateNotificationStateFor characteristic: CBCharacteristic, error: Error?) {
        guard characteristic.uuid == txID else { return }
        if let error {
            log("订阅失败：\(error.localizedDescription)")
            return
        }
        if characteristic.isNotifying {
            log("已订阅，设备就绪")
            onReady?()
        }
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard peripheral == self.peripheral, characteristic === tx, error == nil, let data = characteristic.value else { return }
        for line in framer.feed(data) {
            onMessage?(decode(line))
        }
    }

    func peripheralIsReady(toSendWriteWithoutResponse peripheral: CBPeripheral) {
        flush()
    }
}
