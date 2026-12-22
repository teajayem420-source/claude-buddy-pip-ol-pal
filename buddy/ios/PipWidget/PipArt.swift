// Pip's pixel art, the same drawing as the desktop, phone page and watch (32 x 26 art pixels).
import UIKit

struct FestiveData: Decodable { let events: [FestiveEvent]; let skins: [PipSkin]? }
/// Pip's body colours ("skins" in pip-festive.json). Outfits go on top of any colour.
struct PipSkin: Decodable { let id: String; let name: String; let body: [String]?; let stripes: [String]?; let under: String?; let face: String }
struct FestiveEvent: Decodable {
    struct When: Decodable { let every: String?; let dates: [String]?; let easter: Int?; let days: Int? }
    struct Art: Decodable { let at: String?; let x: Int; let y: Int; let rows: [String]; let colors: [String: String] }
    struct Effect: Decodable { let type: String; let colors: [String] }
    let id: String
    let name: String
    let say: String?
    let sky: String?
    let when: When
    let art: [Art]?
    let effect: Effect?
}

enum Festive {
    static let parsed: FestiveData? = {
        guard let url = Bundle.main.url(forResource: "pip-festive", withExtension: "json"),
              let data = try? Data(contentsOf: url) else { return nil }
        return try? JSONDecoder().decode(FestiveData.self, from: data)
    }()
    static let all: [FestiveEvent] = parsed?.events ?? []
    static let skins: [PipSkin] = parsed?.skins ?? []

    static func easter(_ y: Int) -> DateComponents {
        let a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3
        let h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4
        let l = (32 + 2 * e + 2 * i - h - k) % 7, m = (a + 11 * h + 22 * l) / 451
        return DateComponents(year: y, month: (h + l - 7 * m + 114) / 31, day: (h + l - 7 * m + 114) % 31 + 1)
    }

    /// every event happening on this day
    static func today(_ date: Date = Date()) -> [FestiveEvent] {
        let cal = Calendar.current
        let day = cal.startOfDay(for: date)
        let year = cal.component(.year, from: day)
        return all.filter { ev in
            var starts: [Date] = []
            for y in [year - 1, year] {
                if let every = ev.when.every {
                    let p = every.split(separator: "-").compactMap { Int($0) }
                    if p.count == 2, let d = cal.date(from: DateComponents(year: y, month: p[0], day: p[1])) { starts.append(d) }
                }
                if let off = ev.when.easter, let e = cal.date(from: easter(y)), let d = cal.date(byAdding: .day, value: off, to: e) { starts.append(d) }
            }
            for s in ev.when.dates ?? [] {
                let p = s.split(separator: "-").compactMap { Int($0) }
                if p.count == 3, let d = cal.date(from: DateComponents(year: p[0], month: p[1], day: p[2])) { starts.append(d) }
            }
            let days = max(1, ev.when.days ?? 1)
            return starts.contains { s in day >= s && day < (cal.date(byAdding: .day, value: days, to: s) ?? s) }
        }
    }
}

enum PipArt {
    static let GW = 32, GH = 26, OX = 5, OY = 4, HZ = 23
    static let D = "2b5d46"
    static let SK: [String: [String]] = ["n": ["6cc79a", "4fa87e", "93dcb7"], "rain": ["86b7b4", "628f8d", "a8d0cd"], "storm": ["5e7f78", "435e58", "7a9a92"]]
    static let SC: [String: [[String]]] = [
        "day": [["9fd8f5", "b8e3f8", "d2eef9"], ["7cc46b", "5aa64f", "4a8f42"]],
        "sunny": [["7fcbf5", "a6dcf8", "ffe8a3"], ["86cf6f", "5aa64f", "4a8f42"]],
        "night": [["1d2747", "26315a", "313d6b"], ["2f5a43", "24402f", "1c3326"]],
        "rain": [["76838f", "8a96a1", "9fa9b3"], ["6c8a74", "5f7d68", "4e6a57"]],
        "storm": [["343b4e", "3f475b", "4b5468"], ["4a5f52", "3d5246", "30443a"]],
        "rainbow": [["a9dcf2", "c6e8f5", "e3f3f8"], ["7cc46b", "5aa64f", "4a8f42"]],
        "alert": [["4a2238", "6b2d3f", "8f3d45"], ["5a4a3a", "463a30", "372d25"]],
        "cloudy": [["a8b8c8", "b8c6d4", "c8d4de"], ["7cb46b", "5a9a4f", "4a8442"]],
        "snow": [["b8c4d6", "cdd6e3", "e2e8f0"], ["f4f8fb", "e2e8ef", "c8d2dc"]],
        "sunset": [["5a3a7a", "c8607a", "f2a060"], ["4a6a4a", "3a5a3a", "2a4a2a"]],
        "fog": [["c8ccd0", "d4d8dc", "e0e3e6"], ["9aa8a0", "8a988f", "7a887f"]],
        "beach": [["7fcbf5", "a6dcf8", "cdeefa"], ["f2dca0", "e8cc88", "d8b870"]],
        "space": [["0b0d1a", "111530", "181c3a"], ["5a5a6a", "45455a", "33334a"]],
    ]
    static let circ: [(Double, Double, Double)] = [(11, 9, 6.2), (5.5, 11, 4.3), (16.5, 11, 4.3), (14, 6, 4.2), (8, 6.5, 3.6)]
    static let mask: [[Bool]] = (0..<16).map { y in (0..<22).map { x in
        y <= 14 && circ.contains { (cx, cy, r) in pow(Double(x) + 0.5 - cx, 2) + pow(Double(y) + 0.5 - cy, 2) <= r * r }
    } }
    static func inM(_ x: Int, _ y: Int) -> Bool { y >= 0 && y < 16 && x >= 0 && x < 22 && mask[y][x] }

    static let E: [String: [Int]] = ["n": [7, 9, 8, 9, 7, 10, 8, 10, 13, 9, 14, 9, 13, 10, 14, 10], "blink": [7, 10, 8, 10, 13, 10, 14, 10],
                                     "wink": [7, 9, 8, 9, 7, 10, 8, 10, 13, 10, 14, 10], "happy": [7, 9, 8, 9, 6, 10, 9, 10, 13, 9, 14, 9, 12, 10, 15, 10]]
    static let MO: [String: [Int]] = ["flat": [10, 12, 11, 12, 12, 12], "smile": [9, 11, 13, 11, 10, 12, 11, 12, 12, 12],
                                      "open": [10, 12, 11, 12, 12, 12, 10, 13, 12, 13], "tiny": [11, 12]]
    static let FEET = [7, 15, 8, 15, 13, 15, 14, 15]
    static let STARS = [9, 3, 14, 1, 19, 4, 28, 2, 30, 8, 6, 8, 12, 10, 23, 9, 3, 13, 29, 14]
    static let TW = [3, 3, 9, 1, 27, 2, 29, 8, 2, 12, 30, 15, 24, 0, 6, 6, 28, 20, 1, 19, 15, 0, 20, 2]
    static let calmMoods: Set<String> = ["idle", "blink", "wink", "curious", "drift", "sunny", "big"]

    static func mixHex(_ a: String, _ b: String, _ t: Double) -> String {
        func ch(_ s: String, _ i: Int) -> Double { Double(UInt8(s.dropFirst(i).prefix(2), radix: 16) ?? 0) }
        return [0, 2, 4].map { String(format: "%02x", Int((ch(a, $0) * (1 - t) + ch(b, $0) * t).rounded())) }.joined()
    }
    /// one body cell in a chosen colour: shade 0 body, 1 edge, 2 highlight
    static func skinCell(_ sk: PipSkin, _ shade: Int, _ y: Int) -> String {
        if let st = sk.stripes, st.count >= 6 {
            let i = min(5, max(0, Int((Double((y - 1) * 6) / 14).rounded(.down)))), base = st[i]
            return shade == 1 ? mixHex(base, "000000", 0.22) : shade == 2 ? mixHex(base, "ffffff", 0.45) : base
        }
        if shade == 0, let u = sk.under, y >= 12 { return u }
        return sk.body?[shade] ?? SK["n"]![shade]
    }

    /// mood: idle, wink, curious, big, sleepy. festSky/worn: today's holiday or chosen outfit. bg: background scene or nil.
    static func grid(mood m: String, frame f: Int, event ev: FestiveEvent?, worn: Bool, bg: String?, skin: PipSkin? = nil) -> [[String?]] {
        var g = [[String?]](repeating: [String?](repeating: nil, count: GW), count: GH)
        func px(_ x: Int, _ y: Int, _ c: String) { if x >= 0 && y >= 0 && x < GW && y < GH { g[y][x] = c } }
        func cells(_ x: Int, _ y: Int, _ w: Int, _ h: Int, _ c: String) { guard w > 0, h > 0 else { return }; for yy in y..<(y + h) { for xx in x..<(x + w) { px(xx, yy, c) } } }
        func shape(_ a: [Int], _ ox: Int, _ oy: Int, _ c: String) { var i = 0; while i + 1 < a.count { px(a[i] + ox, a[i + 1] + oy, c); i += 2 } }
        func cloudlet(_ x: Int, _ y: Int, _ c: String) { for (a, b) in [(1, 0), (2, 0), (3, 0), (0, 1), (1, 1), (2, 1), (3, 1), (4, 1)] { px(x + a, y + b, c) } }

        let calm = calmMoods.contains(m)
        var scene = ["sunny": "sunny", "big": "sunny", "sleepy": "night"][m] ?? "day"
        if let ev = ev, !worn, calm { scene = ev.sky == "night" ? "night" : ev.sky == "sunny" ? "sunny" : "day" }
        if let bg = bg, SC[bg] != nil, calm || m == "sleepy" { scene = bg }
        let sky = SC[scene]![0], gr = SC[scene]![1], band = Int((Double(HZ) / 3).rounded(.up))
        for i in 0..<3 { cells(0, i * band, GW, min(band, HZ - i * band), sky[i]) }
        cells(0, HZ, GW, 1, gr[0]); cells(0, HZ + 1, GW, GH - HZ - 1, gr[1])
        for x in [2, 9, 17, 25, 30] { px(x, HZ - 1, gr[0]); px(x + 1, HZ + 2, gr[2]) }
        if ["day", "sunny", "rainbow", "beach"].contains(scene) { cloudlet((f / 4 + 3) % 40 - 6, 2, "f4fbff"); cloudlet((f / 6 + 22) % 40 - 6, 8, "eaf6fb") }
        if scene == "cloudy" { for (x, y, s) in [(3, 1, 4), (22, 3, 6), (12, 7, 5), (28, 10, 3)] { cloudlet((f / s + x) % 40 - 6, y, "e4e9ee"); cloudlet((f / s + x + 3) % 40 - 6, y + 1, "d2d9e0") } }
        if scene == "night" { for i in stride(from: 0, to: STARS.count, by: 2) where (f + i) % 5 != 0 { px(STARS[i], STARS[i + 1], "fff6c8") } }
        if scene == "rain" || scene == "storm" { var i = 0, x = 1; while x < GW { let y = (f * 3 + i * 7) % HZ; px(x, y, "b5c0ca"); px(x, y + 1, "b5c0ca"); i += 1; x += 4 } }
        if scene == "fog" { for i in 0..<6 { cells((f / 5 + i * 7) % 38 - 6, 8 + i * 2, 7, 1, "eef0f2") } }
        if scene == "snow" { for i in 0..<11 { px((1 + i * 3 + (f / 4) % 2) % GW, (f + i * 5) % HZ, "ffffff") }; for x in [3, 12, 20, 27] { px(x, HZ - 1, "f4f8fb") } }
        if scene == "sunset" { cells(0, HZ - 1, 7, 1, "f2a060"); cells(1, HZ - 2, 5, 1, "f5b83a"); cells(2, HZ - 3, 3, 1, "f5c842") }
        if scene == "rainbow" {
            let rb = ["e8605a", "f2a541", "f5d547", "66bb6a", "4fa3e0", "8f6bd6"], cx = Double(OX + 11), cy = OY + 13
            for y in 0..<cy { for x in 0..<GW {
                let b = Int((15.5 - hypot(Double(x) + 0.5 - cx, Double(y) + 0.5 - Double(cy))).rounded(.down))
                if b >= 0 && b < 6 { px(x, y, rb[(b + f) % 6]) }
            } }
        }
        if scene == "beach" { cells(26, 1, 3, 3, "f5c842"); cells(0, HZ - 3, GW, 3, "4fa3e0"); for i in 0..<6 { px((f + i * 6) % GW, HZ - 3 + i % 3, "cdeefa") } }
        if scene == "space" {
            for i in stride(from: 0, to: STARS.count, by: 2) where (f + i) % 4 != 0 { px(STARS[i], STARS[i + 1], "ffffff") }
            for (x, y) in [(4, 2), (17, 1), (25, 6), (1, 9), (31, 12)] { px(x, y, "c8c8ff") }
            cells(25, 2, 4, 3, "b38ce8"); cells(26, 1, 2, 1, "b38ce8"); cells(26, 5, 2, 1, "b38ce8"); cells(23, 3, 8, 1, "f2d0a0")
        }
        if let ev = ev, let fx = ev.effect, calm, !fx.colors.isEmpty {
            let cols = fx.colors
            if fx.type == "fall" { for i in 0..<11 { px(1 + i * 3, (f * 2 + i * 7) % GH, cols[(i + f / 3) % cols.count]) } }
            if fx.type == "twinkle" { for i in stride(from: 0, to: TW.count, by: 2) where (f + i / 2) % 3 != 0 { px(TW[i], TW[i + 1], cols[(i / 2) % cols.count]) } }
        }

        let dx = 0, dy = m == "big" ? (f % 2 == 1 ? -1 : 1) : (f % 4 < 2 ? 0 : 1)
        let sk = SK["n"]!
        for y in 0..<16 { for x in 0..<22 where mask[y][x] {
            let edge = !inM(x - 1, y) || !inM(x + 1, y) || !inM(x, y - 1) || !inM(x, y + 1)
            let shade = edge ? 1 : (!inM(x, y - 2) || !inM(x - 2, y)) && x < 12 && y < 10 ? 2 : 0
            px(x + OX + dx, y + OY + dy, skin.map { skinCell($0, shade, y) } ?? sk[shade])
        } }
        var e = E["n"]!, mo = MO["flat"]!
        if m == "wink" { e = E["wink"]! }
        if m == "curious" { mo = MO["tiny"]! }
        if m == "sunny" { e = E["happy"]!; mo = MO["smile"]! }
        if m == "big" { e = E["happy"]!; mo = MO["open"]! }
        if m == "sleepy" { e = E["blink"]!; mo = MO["tiny"]! }
        let fx = OX + dx, fy = OY + dy
        let face = skin?.face ?? D
        shape(e, fx, fy, face); shape(mo, fx, fy, face); shape(FEET, fx, fy, face)
        if m == "big" { px(11 + fx, 13 + fy, "e87c8a") }
        if let ev = ev {
            for a in ev.art ?? [] {
                for (j, row) in a.rows.enumerated() {
                    for (i, ch) in row.enumerated() {
                        guard let col = a.colors[String(ch)] else { continue }
                        if a.at == "pip" { px(a.x + i + fx, a.y + j + fy, col) } else { px(a.x + i, a.y + j, col) }
                    }
                }
            }
        }
        return g
    }

    static func image(mood: String, frame: Int, event: FestiveEvent?, worn: Bool, bg: String?, skin: PipSkin? = nil, scale: Int = 8) -> UIImage {
        let g = grid(mood: mood, frame: frame, event: event, worn: worn, bg: bg, skin: skin)
        let format = UIGraphicsImageRendererFormat()
        format.scale = 1
        let s = CGFloat(scale)
        return UIGraphicsImageRenderer(size: CGSize(width: CGFloat(GW) * s, height: CGFloat(GH) * s), format: format).image { ctx in
            for y in 0..<GH { for x in 0..<GW {
                guard let hex = g[y][x], let v = UInt32(hex, radix: 16) else { continue }
                UIColor(red: CGFloat((v >> 16) & 255) / 255, green: CGFloat((v >> 8) & 255) / 255, blue: CGFloat(v & 255) / 255, alpha: 1).setFill()
                ctx.fill(CGRect(x: CGFloat(x) * s, y: CGFloat(y) * s, width: s, height: s))
            } }
        }
    }
}
