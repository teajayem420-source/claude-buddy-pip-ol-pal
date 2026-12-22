// Pip on the iPhone home screen (iOS 17+). Pick his colour, outfit and background by long-pressing the widget > Edit Widget.
// The medium size has a Joke button (tap for the setup, tap again for the punchline) and shortcuts into the app.
import WidgetKit
import SwiftUI
import AppIntents

// MARK: - widget settings
enum BackgroundChoice: String, AppEnum {
    case auto, live, day, sunny, cloudy, night, sunset, rain, storm, snow, fog, rainbow, beach, space
    static var typeDisplayRepresentation: TypeDisplayRepresentation = "Background"
    static var caseDisplayRepresentations: [BackgroundChoice: DisplayRepresentation] = [
        .auto: "Auto (follows the time of day)", .live: "Live weather where I am", .day: "Day", .sunny: "Sunny", .cloudy: "Cloudy",
        .night: "Night", .sunset: "Sunset", .rain: "Rain", .storm: "Storm", .snow: "Snow", .fog: "Fog", .rainbow: "Rainbow", .beach: "Beach", .space: "Space",
    ]
}

struct PipConfig: WidgetConfigurationIntent {
    static var title: LocalizedStringResource = "Pip"
    static var description = IntentDescription("Pick Pip's colour, outfit and background.")
    @Parameter(title: "Colour", default: .minty) var colour: SkinChoice
    @Parameter(title: "Outfit", default: .nude) var outfit: OutfitChoice
    @Parameter(title: "Background", default: .auto) var background: BackgroundChoice
}

// MARK: - jokes right in the widget (never repeats)
enum Jokes {
    static let store = UserDefaults.standard
    static var active: Bool { store.integer(forKey: "jokeStage") > 0 && Date().timeIntervalSince1970 - store.double(forKey: "jokeTime") < 300 }
    static var stage: Int { active ? store.integer(forKey: "jokeStage") : 0 }

    static func next() {
        if stage == 1 { store.set(2, forKey: "jokeStage"); store.set(Date().timeIntervalSince1970, forKey: "jokeTime"); return }
        var told = Set(store.stringArray(forKey: "told") ?? [])
        let text = (Bundle.main.url(forResource: "pip-jokes", withExtension: "txt").flatMap { try? String(contentsOf: $0, encoding: .utf8) }) ?? ""
        let fresh = text.components(separatedBy: .newlines).map { $0.trimmingCharacters(in: .whitespaces) }
            .filter { $0.contains("|") && !$0.hasPrefix("#") && !told.contains($0) }
        var setup = "I'm out of new jokes!", punch = "Ask Claude to teach me more."
        if let pick = fresh.randomElement() {
            told.insert(pick)
            let parts = pick.split(separator: "|", maxSplits: 1).map { $0.trimmingCharacters(in: .whitespaces) }
            setup = parts[0]; punch = parts.count > 1 ? parts[1] : ""
        }
        store.set(Array(told), forKey: "told")
        store.set(setup, forKey: "jokeSetup"); store.set(punch, forKey: "jokePunch")
        store.set(1, forKey: "jokeStage"); store.set(Date().timeIntervalSince1970, forKey: "jokeTime")
    }
}

struct JokeIntent: AppIntent {
    static var title: LocalizedStringResource = "Tell me a joke"
    func perform() async throws -> some IntentResult { Jokes.next(); return .result() }
}

// MARK: - live weather (rough location from your internet address, then Open-Meteo)
enum Weather {
    static func scene() async -> String? {
        let d = UserDefaults.standard
        if let s = d.string(forKey: "liveScene"), Date().timeIntervalSince1970 - d.double(forKey: "liveTime") < 1200 { return s }
        do {
            let (ipData, _) = try await URLSession.shared.data(from: URL(string: "https://ipinfo.io/json")!)
            guard let ip = try JSONSerialization.jsonObject(with: ipData) as? [String: Any], let loc = ip["loc"] as? String else { return d.string(forKey: "liveScene") }
            let p = loc.split(separator: ",")
            guard p.count == 2, let url = URL(string: "https://api.open-meteo.com/v1/forecast?latitude=\(p[0])&longitude=\(p[1])&current=weather_code,is_day&timezone=auto") else { return nil }
            let (wd, _) = try await URLSession.shared.data(from: url)
            guard let w = try JSONSerialization.jsonObject(with: wd) as? [String: Any], let cur = w["current"] as? [String: Any],
                  let code = (cur["weather_code"] as? NSNumber)?.intValue else { return d.string(forKey: "liveScene") }
            let day = ((cur["is_day"] as? NSNumber)?.intValue ?? 1) == 1
            let scene: String
            switch code {
            case 95, 96, 99: scene = "storm"
            case 71, 73, 75, 77, 85, 86: scene = "snow"
            case 51, 53, 55, 56, 57, 61, 63, 65, 66, 67, 80, 81, 82: scene = "rain"
            case 45, 48: scene = "fog"
            case 2, 3: scene = day ? "cloudy" : "night"
            default: scene = day ? "sunny" : "night"
            }
            d.set(scene, forKey: "liveScene"); d.set(Date().timeIntervalSince1970, forKey: "liveTime")
            return scene
        } catch { return d.string(forKey: "liveScene") }
    }
}

// MARK: - timeline
struct PipEntry: TimelineEntry {
    let date: Date
    let image: UIImage
    let say: String
    let jokeLabel: String
}

struct Provider: AppIntentTimelineProvider {
    func placeholder(in context: Context) -> PipEntry {
        PipEntry(date: Date(), image: PipArt.image(mood: "idle", frame: 1, event: nil, worn: false, bg: nil), say: "hi! just floating", jokeLabel: "Joke")
    }

    func snapshot(for configuration: PipConfig, in context: Context) async -> PipEntry {
        await entries(for: configuration).first ?? placeholder(in: context)
    }

    func timeline(for configuration: PipConfig, in context: Context) async -> Timeline<PipEntry> {
        Timeline(entries: await entries(for: configuration), policy: .atEnd)
    }

    private func entries(for config: PipConfig) async -> [PipEntry] {
        var bg: String? = nil
        switch config.background {
        case .auto: bg = nil
        case .live: bg = await Weather.scene()
        default: bg = config.background.rawValue
        }
        let now = Date()
        let skin = Festive.skins.first { $0.id == config.colour.rawValue }
        var out: [PipEntry] = []
        if Jokes.active {   // the joke, then back to normal after 5 minutes
            let punch = Jokes.stage == 2
            let say = punch ? (Jokes.store.string(forKey: "jokePunch") ?? "") : (Jokes.store.string(forKey: "jokeSetup") ?? "")
            out.append(entry(at: now, mood: punch ? "big" : "curious", say: say, bg: bg, skin: skin, outfit: config.outfit, jokeLabel: punch ? "Joke" : "Answer!", joke: true))
            let end = Date(timeIntervalSince1970: Jokes.store.double(forKey: "jokeTime") + 300)
            out += normal(from: end, bg: bg, skin: skin, outfit: config.outfit)
        } else {
            out += normal(from: now, bg: bg, skin: skin, outfit: config.outfit)
        }
        return out
    }

    private func normal(from start: Date, bg: String?, skin: PipSkin?, outfit: OutfitChoice) -> [PipEntry] {
        let idle = [("idle", "hi! just floating"), ("curious", "what are we making?"), ("wink", "*wink*"), ("idle", "drifting by")]
        return (0..<8).map { i in   // a new look every 15 minutes for 2 hours
            let t = start.addingTimeInterval(Double(i) * 900)
            let hour = Calendar.current.component(.hour, from: t)
            let (mood, say) = hour < 6 ? ("sleepy", "drifting off...") : idle[i % idle.count]
            return entry(at: t, mood: mood, say: say, bg: bg, skin: skin, outfit: outfit, jokeLabel: "Joke")
        }
    }

    private func entry(at t: Date, mood: String, say: String, bg: String?, skin: PipSkin?, outfit: OutfitChoice, jokeLabel: String, joke: Bool = false) -> PipEntry {
        let hits = Festive.today(t)
        var ev: FestiveEvent? = nil, worn = false, text = say
        if !hits.isEmpty {   // holidays: Pip dresses up and says the greeting (unless he's telling a joke)
            ev = hits[Calendar.current.component(.minute, from: t) % hits.count]
            if !joke { text = ev?.say ?? say }
        } else if outfit != .nude {
            ev = Festive.all.first { $0.id == outfit.rawValue }; worn = ev != nil
        }
        let frame = Int(t.timeIntervalSince1970 / 900) % 4
        return PipEntry(date: t, image: PipArt.image(mood: mood, frame: frame, event: ev, worn: worn, bg: bg, skin: skin), say: text, jokeLabel: jokeLabel)
    }
}

// MARK: - looks
struct PipWidgetView: View {
    @Environment(\.widgetFamily) var family
    let entry: PipEntry
    private let ink = Color(red: 0.12, green: 0.23, blue: 0.18)
    private let mint = Color(red: 0.17, green: 0.36, blue: 0.27)

    var picture: some View {
        Image(uiImage: entry.image).interpolation(.none).resizable().aspectRatio(contentMode: .fit)
            .clipShape(RoundedRectangle(cornerRadius: 10))
    }
    var bubble: some View {
        Text(entry.say).font(.system(size: 12)).foregroundColor(ink).multilineTextAlignment(.center)
            .lineLimit(3).minimumScaleFactor(0.8)
            .padding(6).frame(maxWidth: .infinity)
            .background(RoundedRectangle(cornerRadius: 8).fill(Color.white))
    }
    func chip(_ label: String, _ panel: String) -> some View {
        Link(destination: URL(string: "pip://open/\(panel)")!) {
            Text(label).font(.system(size: 11, weight: .semibold)).foregroundColor(.white)
                .frame(maxWidth: .infinity, minHeight: 26).background(RoundedRectangle(cornerRadius: 8).fill(mint))
        }
    }

    var body: some View {
        if family == .systemSmall {
            VStack(spacing: 4) { picture; bubble }
        } else {
            HStack(spacing: 8) {
                picture
                VStack(spacing: 5) {
                    bubble
                    Button(intent: JokeIntent()) {
                        Text(entry.jokeLabel).font(.system(size: 11, weight: .semibold)).foregroundColor(.white)
                            .frame(maxWidth: .infinity, minHeight: 26).background(RoundedRectangle(cornerRadius: 8).fill(mint))
                    }.buttonStyle(.plain)
                    HStack(spacing: 4) { chip("Food", "food"); chip("Gas", "gas"); chip("Games", "games") }
                }
            }
        }
    }
}

struct PipHomeWidget: Widget {
    var body: some WidgetConfiguration {
        AppIntentConfiguration(kind: "PipWidget", intent: PipConfig.self, provider: Provider()) { entry in
            PipWidgetView(entry: entry)
                .containerBackground(Color(red: 0.933, green: 0.965, blue: 0.945), for: .widget)
                .widgetURL(URL(string: "pip://open/home"))
        }
        .configurationDisplayName("Pip")
        .description("Pip the cloud buddy, with jokes, holidays and weather.")
        .supportedFamilies([.systemSmall, .systemMedium])
    }
}

@main
struct PipWidgets: WidgetBundle {
    var body: some Widget { PipHomeWidget() }
}
