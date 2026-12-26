// This iPhone as one more pair of ears: lists the Bluetooth gadgets it hears, and once you link it to Pip on your PC
// (address and pairing code from Pip's menu > Phone link) shares them with the house. It only listens; nothing is sent
// to the gadgets. It works while Pip is open.
//
// What Apple doesn't allow: apps never see a gadget's real address, so finds here can't be matched with what the PC or
// the boards heard, and iOS keeps Find My broadcasts to itself, so AirTags probably won't show up.
import CoreBluetooth
import Network
import UIKit

final class PipListener: NSObject, CBCentralManagerDelegate {
    static let shared = PipListener()

    private struct Heard { var type: String, what: String, conf: String, rssi: Int, first: Date, last: Date, home: Date? }
    private struct Link: Codable { var host: String, port: UInt16, code: String, id: String }
    private struct Kind: Decodable { let type: String; let name: String?; let conf: String?; let id: Int? }
    private struct Signatures: Decodable { let uuid: [Kind]; let mfg: [Kind]; let names: [Kind] }

    private static let words = ["FLOCK": "Flock plate camera", "AXON": "police body camera", "META": "camera glasses", "SKIMMER": "card skimmer",
        "RAVEN": "gunshot microphone", "AIRTAG": "AirTag", "DRONE": "drone", "ALPR": "plate reader", "CAMERA": "camera", "SAMSUNG_TAG": "Samsung SmartTag",
        "GOOGLE_TAG": "Find Hub tracker", "TILE": "Tile tracker", "RING": "Ring camera", "HACKER": "hacker gadget"]
    private static let trackers: Set = ["AIRTAG", "SAMSUNG_TAG", "GOOGLE_TAG", "TILE"]
    private static let quiet: Set = ["IBEACON", "LISTENER", "LORAWAN", "MINE"]
    private static let keep: TimeInterval = 3600, every: TimeInterval = 20

    var onChange: ((String) -> Void)?      // gets the JSON the page shows
    private var central: CBCentralManager?
    private var heard: [UUID: Heard] = [:]  // in memory only
    private var link: Link?
    private var state = "off"
    private var sentAt: Date?
    private var home = false                // the linked PC answered a moment ago, so what's heard now is at home
    private var active = false, busy = false
    private var timer: Timer?
    private var tries = 0                   // goes up when you link or unlink, so late answers to an older try are ignored

    private lazy var signatures: Signatures? = {
        guard let url = Bundle.main.url(forResource: "pip-gadgets", withExtension: "json"), let d = try? Data(contentsOf: url) else { return nil }
        return try? JSONDecoder().decode(Signatures.self, from: d)
    }()
    private lazy var file: URL = {
        let dir = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir.appendingPathComponent("pip-link.json")
    }()

    private override init() {
        super.init()
        if let d = try? Data(contentsOf: file), let l = try? JSONDecoder().decode(Link.self, from: d) { link = l; state = "starting" }
    }

    // MARK: the app opening and closing
    func resume() {
        guard !active else { return }
        active = true
        if link != nil || CBManager.authorization == .allowedAlways { startCentral() }
        timer = Timer.scheduledTimer(withTimeInterval: PipListener.every, repeats: true) { [weak self] _ in self?.round() }
        round()
    }

    func pause() {
        active = false; home = false
        timer?.invalidate(); timer = nil
        if central?.state == .poweredOn { central?.stopScan() }
        UIApplication.shared.isIdleTimerDisabled = false
    }

    private func round() {
        guard active else { return }
        heard = heard.filter { Date().timeIntervalSince($0.value.last) < PipListener.keep }
        if let l = link, state != "code", !busy { share(l, saving: false) }
        push()
    }

    // MARK: called from Pip's page
    func handle(_ m: [String: Any]) {
        switch m["do"] as? String {
        case "listen": startCentral(); push()                 // iOS asks about Bluetooth the first time
        case "link": tryLink(m["address"] as? String ?? "", m["code"] as? String ?? "")
        case "unlink":
            try? FileManager.default.removeItem(at: file)
            tries += 1; busy = false; link = nil; home = false; state = "off"; sentAt = nil; push()
        case "awake": UIApplication.shared.isIdleTimerDisabled = active && (m["on"] as? Bool ?? false)
        default: break
        }
    }

    private func tryLink(_ address: String, _ code: String) {
        guard let (host, port) = PipListener.homeAddress(address) else { state = "address"; push(); return }
        guard code.count == 6, code.allSatisfy({ $0.isASCII && $0.isNumber }) else { state = "digits"; push(); return }
        startCentral()
        for id in heard.keys { heard[id]?.home = nil }        // only share what's heard from now on
        tries += 1; state = "linking"; push()
        let id = link?.id ?? UUID().uuidString.replacingOccurrences(of: "-", with: "").lowercased()
        share(Link(host: host, port: port, code: code, id: id), saving: true)
    }

    // "http://192.168.1.20:4211/" -> ("192.168.1.20", 4211), or nil. Home addresses only, so the code can't go to the internet.
    static func homeAddress(_ s: String) -> (String, UInt16)? {
        var t = s.trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
        if t.hasPrefix("http://") { t.removeFirst(7) }
        if t.hasSuffix("/") { t.removeLast() }
        let halves = t.split(separator: ":", omittingEmptySubsequences: false)
        guard halves.count <= 2 else { return nil }
        let parts = halves[0].split(separator: ".", omittingEmptySubsequences: false)
        let digits = parts.allSatisfy { !$0.isEmpty && $0.count <= 3 && $0.allSatisfy { $0.isASCII && $0.isNumber } }
        let b = parts.compactMap { UInt8($0) }
        guard digits, parts.count == 4, b.count == 4 else { return nil }
        guard b[0] == 10 || (b[0] == 172 && (16...31).contains(b[1])) || (b[0] == 192 && b[1] == 168) else { return nil }
        guard let port = halves.count == 2 ? UInt16(halves[1]) : 4211, port > 0 else { return nil }
        return (b.map { String($0) }.joined(separator: "."), port)
    }

    // MARK: listening
    private func startCentral() {
        if central == nil { central = CBCentralManager(delegate: self, queue: .main, options: [CBCentralManagerOptionShowPowerAlertKey: false]) }
        else { scan() }
    }

    private func scan() {
        guard active, let c = central, c.state == .poweredOn, !c.isScanning else { return }
        c.scanForPeripherals(withServices: nil, options: [CBCentralManagerScanOptionAllowDuplicatesKey: true])   // repeats too, for a fresh signal
    }

    func centralManagerDidUpdateState(_ central: CBCentralManager) { scan(); push() }

    func centralManager(_ central: CBCentralManager, didDiscover p: CBPeripheral, advertisementData ad: [String: Any], rssi RSSI: NSNumber) {
        let rssi = RSSI.intValue
        guard rssi < 20, rssi >= -127, let k = kind(ad, name: ad[CBAdvertisementDataLocalNameKey] as? String) else { return }
        let now = Date(), at = home ? now : nil
        if var h = heard[p.identifier], h.type == k.type { h.what = k.what; h.conf = k.conf; h.rssi = rssi; h.last = now; h.home = at ?? h.home; heard[p.identifier] = h }
        else { heard[p.identifier] = Heard(type: k.type, what: k.what, conf: k.conf, rssi: rssi, first: now, last: now, home: at) }
    }

    // What one broadcast is, or nil. The same rules as PipGuard.java, with the parts iOS lets apps see.
    private func kind(_ ad: [String: Any], name: String?) -> (type: String, what: String, conf: String)? {
        guard let s = signatures else { return nil }
        func hit(_ list: [Kind], _ id: Int) -> (type: String, what: String, conf: String)? {
            list.first { $0.id == id }.map { ($0.type, $0.name ?? "", $0.conf ?? "HIGH") }
        }
        func short(_ u: CBUUID) -> Int? { u.data.count == 2 ? Int(u.data[0]) << 8 | Int(u.data[1]) : nil }
        let maker = [UInt8](ad[CBAdvertisementDataManufacturerDataKey] as? Data ?? Data())
        if maker.count >= 3, maker[0] == 0x4C, maker[1] == 0, maker[2] == 0x12 { return ("AIRTAG", "Find My", "HIGH") }
        for (u, data) in ad[CBAdvertisementDataServiceDataKey] as? [CBUUID: Data] ?? [:] {
            guard let id = short(u) else { continue }
            if id == 0xFFFA { return ("DRONE", "Remote ID", "HIGH") }
            if id == 0xFEAA {   // shared with ordinary beacons: only these two frames are Find Hub trackers
                if let f = data.first, f == 0x40 || f == 0x41 { return ("GOOGLE_TAG", "Find Hub", "HIGH") }
                continue
            }
            if let m = hit(s.uuid, id) { return m }
        }
        for u in ad[CBAdvertisementDataServiceUUIDsKey] as? [CBUUID] ?? [] {
            if let id = short(u), id != 0xFEAA, let m = hit(s.uuid, id) { return m }
        }
        if maker.count >= 2, let m = hit(s.mfg, Int(maker[0]) | Int(maker[1]) << 8), m.type != "AIRTAG" { return m }   // Apple's code alone is every iPhone
        if let n = name, !n.isEmpty {
            if let m = s.names.first(where: { k in k.name.map { !$0.isEmpty && n.uppercased().hasPrefix($0.uppercased()) } ?? false }) { return (m.type, n, "HIGH") }
            if n.range(of: "^([0-9]{10}|FS-[0-9A-Fa-f]+)$", options: .regularExpression) != nil { return ("FLOCK", n, "HIGH") }
        }
        return nil
    }

    // MARK: telling the PC
    // First asks without the code. Only Pip answers "pair", so on someone else's Wi-Fi the code isn't sent to whatever has that address.
    private func share(_ l: Link, saving: Bool) {
        busy = true
        let mine = tries
        request(l, "GET", "/api/state", code: nil, body: nil) { [weak self] status, text in
            guard let self = self, self.tries == mine else { return }
            if status == 429 { self.finish("wait", l, saving); return }
            guard status == 401, text.contains("\"pair\"") else { self.finish(status == -1 ? "lan" : "away", l, saving); return }
            let body = try? JSONSerialization.data(withJSONObject: ["id": l.id, "name": "iPhone", "gadgets": self.rows()])
            self.request(l, "POST", "/api/gadgets/phone", code: l.code, body: body) { [weak self] status, _ in
                guard let self = self, self.tries == mine else { return }
                switch status {
                case 200: self.sentAt = Date(); self.finish(self.central?.state == .poweredOn ? "ok" : "nobt", l, saving)
                case 401: self.finish("code", l, saving)
                case 429: self.finish("wait", l, saving)
                case 404: self.finish("old", l, saving)
                default: self.finish("away", l, saving)
                }
            }
        }
    }

    private func finish(_ s: String, _ l: Link, _ saving: Bool) {
        busy = false
        let good = s == "ok" || s == "nobt"
        if saving && good { link = l; save(l) }
        home = good && active
        state = s; push()
    }

    private func save(_ l: Link) {
        guard let d = try? JSONEncoder().encode(l) else { return }
        try? d.write(to: file, options: [.atomic, .completeFileProtection])
        var u = file, v = URLResourceValues(); v.isExcludedFromBackup = true
        try? u.setResourceValues(v)
    }

    // The list the PC expects. iOS hides the address, so a stand-in is made from the ID iOS gives this app: it stays
    // the same on this iPhone and matches nothing else.
    private func rows() -> [[String: Any]] {
        let now = Date()
        let list = heard.filter { $0.value.home != nil && !PipListener.quiet.contains($0.value.type) && now.timeIntervalSince($0.value.home!) < PipListener.keep }
            .sorted { $0.value.home! > $1.value.home! }.prefix(40)
        return list.map { id, h in
            let b = withUnsafeBytes(of: id.uuid) { Array($0) }
            let mac = (0..<6).map { String(format: "%02X", b[$0] ^ b[$0 + 10]) }.joined(separator: ":")
            let age = max(0, Int(now.timeIntervalSince(h.home!)))
            let what = String(h.what.prefix(60))
            return ["mac": mac, "type": h.type, "what": what, "conf": h.conf, "ble": true, "rssi": h.rssi, "age": age, "first": max(age, min(3600, Int(now.timeIntervalSince(h.first))))]
        }
    }

    // A tiny web request over Wi-Fi only. Gives back the status (0: no answer, -1: iOS blocked the local network) and the start of the answer.
    private func request(_ l: Link, _ method: String, _ path: String, code: String?, body: Data?, done: @escaping (Int, String) -> Void) {
        let how = NWParameters.tcp
        how.requiredInterfaceType = .wifi
        guard let port = NWEndpoint.Port(rawValue: l.port) else { done(0, ""); return }
        let c = NWConnection(host: NWEndpoint.Host(l.host), port: port, using: how)
        var got = Data(), over = false
        func end(_ s: Int) { if over { return }; over = true; c.cancel(); done(s, String(decoding: got, as: UTF8.self)) }
        func answer() {
            let first = String(decoding: got.prefix(16), as: UTF8.self).split(separator: " ")
            end(first.count >= 2 && first[0].hasPrefix("HTTP/1.") ? Int(first[1].prefix(3)) ?? 0 : 0)
        }
        func read() {
            c.receive(minimumIncompleteLength: 1, maximumLength: 4096) { d, _, last, error in
                if let d = d { got.append(d) }
                if last || error != nil || got.count >= 4096 { answer() } else { read() }
            }
        }
        c.stateUpdateHandler = { s in
            switch s {
            case .ready:
                var head = "\(method) \(path) HTTP/1.1\r\nHost: \(l.host)\r\nConnection: close\r\n"
                if let k = code { head += "X-Pip-Key: \(k)\r\n" }
                if let b = body { head += "Content-Type: application/json\r\nContent-Length: \(b.count)\r\n" }
                c.send(content: Data((head + "\r\n").utf8) + (body ?? Data()), completion: .contentProcessed { e in if e != nil { end(0) } })
                read()
            case .waiting: if c.currentPath?.unsatisfiedReason == .localNetworkDenied { end(-1) }
            case .failed: end(0)
            default: break
            }
        }
        c.start(queue: .main)
        DispatchQueue.main.asyncAfter(deadline: .now() + 6) { end(0) }
    }

    // MARK: what the page shows
    func push() {
        let now = Date(), iso = ISO8601DateFormatter()
        let near = heard.values.map { h -> [String: Any] in
            let quiet = PipListener.quiet.contains(h.type) ? "not a worry" : PipListener.trackers.contains(h.type) ? "tracker" : h.conf == "LOW" ? "chip maker only" : ""
            let label = h.type == "IBEACON" ? "shop beacon" : h.type == "LISTENER" ? "smart speaker" : PipListener.words[h.type] ?? "gadget"
            return ["type": h.type, "label": label, "what": h.what, "via": "Bluetooth", "conf": h.conf, "rssi": h.rssi, "quiet": quiet,
                    "now": now.timeIntervalSince(h.last) < 60, "last": iso.string(from: h.last)]
        }.sorted { a, b in
            let x = a["now"] as! Bool, y = b["now"] as! Bool
            return x == y ? (a["rssi"] as! Int) > (b["rssi"] as! Int) : x
        }
        var o: [String: Any] = ["linked": link != nil, "state": state, "nearby": near, "checked": iso.string(from: now)]
        o["bt"] = CBManager.authorization == .notDetermined ? "ask" : CBManager.authorization != .allowedAlways ? "denied" : central?.state == .poweredOff ? "off" : "on"
        if let l = link { o["address"] = "\(l.host):\(l.port)" }
        if let s = sentAt { o["sent"] = s.timeIntervalSince1970 * 1000 }
        if let d = try? JSONSerialization.data(withJSONObject: o) { onChange?(String(decoding: d, as: UTF8.self)) }
    }
}
