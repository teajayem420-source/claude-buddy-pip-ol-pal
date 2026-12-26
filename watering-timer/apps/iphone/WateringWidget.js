// Watering timer home-screen widget for the free Scriptable app (iPhone / iPad).
// Run once inside Scriptable to enter the timer's address and read-only widget key.
const ADDRESS = "watering.address", KEY = "watering.key";

function cleanAddress(text) {
  const m = /^(?:http:\/\/)?([A-Za-z0-9.-]+(?::\d{1,5})?)\/?$/.exec(String(text).trim());
  return m ? "http://" + m[1] : null;
}

function status(z, s) {
  if (z.tripped) return "Safety limit";
  if (z.open) return "Watering";
  if (s.paused) return "Paused";
  if (s.drought.on && z.block) return "Drought hold";
  if (!z.enabled) return "Auto off";
  if (z.mode == 1 && z.pct < 0) return "Probe not ready";
  const sun = !z.drip && (s.harsh || !s.evening);
  if (z.wait == 1 || (sun && (z.mode == 0 || (z.mode == 1 && z.thirsty)))) return "Waiting for sun";
  return z.wait ? "Waiting" : "Ready";
}

async function tell(title) {
  const a = new Alert();
  a.title = title;
  a.addAction("OK");
  await a.presentAlert();
}

async function setUp() {
  const a = new Alert();
  a.title = "Watering timer";
  a.message = "In the timer app press Show widget key, then enter both here.";
  a.addTextField("Address", Keychain.contains(ADDRESS) ? Keychain.get(ADDRESS) : "http://watering.local");
  a.addSecureTextField("Widget key", "");
  a.addAction("Save");
  a.addCancelAction("Skip");
  if ((await a.presentAlert()) < 0) return;
  const address = cleanAddress(a.textFieldValue(0)), key = a.textFieldValue(1).trim();
  if (!address || !/^[0-9a-f]{32}$/.test(key)) return tell("Check the address and the 32-character key");
  Keychain.set(ADDRESS, address);
  Keychain.set(KEY, key);
}

async function load() {
  if (!Keychain.contains(ADDRESS) || !Keychain.contains(KEY)) return { error: "Run in Scriptable to set up" };
  const r = new Request(Keychain.get(ADDRESS) + "/api/state");
  r.headers = { "X-Widget-Key": Keychain.get(KEY) };
  r.timeoutInterval = 8;
  try {
    const text = await r.loadString();
    if (r.response.statusCode == 401) return { error: "Widget key no longer valid" };
    if (r.response.statusCode != 200) return { error: "Timer error" };
    return { state: JSON.parse(text) };
  } catch (e) {
    return { error: "Not connected" };
  }
}

function draw(data, family) {
  const ink = Color.dynamic(new Color("#1c2a22"), new Color("#e6eee8"));
  const dim = Color.dynamic(new Color("#5b6a61"), new Color("#9cada2"));
  const go = Color.dynamic(new Color("#17694a"), new Color("#63c79a"));
  const w = new ListWidget(), small = family == "small";
  w.backgroundColor = Color.dynamic(Color.white(), new Color("#1c2620"));
  const line = (box, text, size, color) => {
    const t = box.addText(text);
    t.font = Font.systemFont(size);
    t.textColor = color;
    t.lineLimit = 1;
    t.minimumScaleFactor = 0.7;
  };
  line(w, "Watering", 13, go);
  if (data.error) line(w, data.error, 13, ink);
  else {
    const s = data.state;
    for (const z of s.zones) {
      w.addSpacer(3);
      const row = w.addStack();
      line(row, z.name, 13, ink);
      row.addSpacer();
      const extra = small ? (z.open ? " on" : "") : "  " + status(z, s);
      line(row, (z.pct >= 0 ? z.pct + "%" : "--") + extra, 13, z.open ? go : dim);
    }
    if (!small) {
      w.addSpacer(3);
      line(w, (s.lux < 0 ? "No light reading" : s.lux + " lux") + (s.drought.on ? ", drought rules on" : ""), 11, dim);
    }
  }
  w.addSpacer(3);
  const f = new DateFormatter();
  f.useShortTimeStyle();
  line(w, "Checked " + f.string(new Date()), 10, dim);
  if (Keychain.contains(ADDRESS)) w.url = Keychain.get(ADDRESS);
  w.refreshAfterDate = new Date(Date.now() + 15 * 60000);
  return w;
}

if (config.runsInWidget) Script.setWidget(draw(await load(), config.widgetFamily));
else {
  await setUp();
  await draw(await load(), "medium").presentMedium();
}
Script.complete();
