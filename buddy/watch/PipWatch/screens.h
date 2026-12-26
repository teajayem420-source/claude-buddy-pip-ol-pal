// Pip's home screen, his menu and everything in it.
#pragma once
bool scanning = false;                           // looking for Wi-Fi networks

// ---------- how he feels right now ----------
uint32_t friendsAt = 0;
void currentLook(Mood &m, String &s) {
  uint32_t now = millis(); struct tm t; bool haveTime = getLocalTime(&t, 0);
  bool news = havePacket && now - lastPacket < PIP_MOOD_TIMEOUT_MS && parseMood(pcMood) != IDLE;
  if (linked()) { m = moodNamed(mirror.mood); s = mirror.say; if (m == JAM && !cfg.dance) { m = IDLE; s = "hi! just floating"; } }
  else if (news) { m = parseMood(pcMood); s = plain(pcSay); }
  else if (haveTime && t.tm_hour < 6) { m = SLEEPY; s = "drifting off..."; }
  else { int i = (now / 4000) % 5; m = IDLE_CYCLE[i]; s = IDLE_SAYS[i]; if (gFest && !gWorn) s = gFest->say; }
  if ((int32_t)(localMoodUntil - now) > 0) m = localMood;
  if ((int32_t)(localSayUntil - now) > 0) s = localSay;
}

void homeScreen() {
  Mood m; String s; currentLook(m, s);
  P = 12; X0 = 13; Y0 = 108; mini = false;
  gfx->fillScreen(0); drawPip(m, frameNo);
  struct tm now; bool haveTime = getLocalTime(&now, 0);
  if (haveTime) {
    char clock[8]; strftime(clock, sizeof(clock), "%H:%M", &now); centerText(clock, 20, 2, 0xFFFF);
    char day[20]; strftime(day, sizeof(day), "%a %d %b", &now); String d = day; if (batteryPct >= 0) d += "  " + String(batteryPct) + "%" + (charging ? "+" : "");
    centerText(d.c_str(), 60, 1, 0xFFFF);
  } else if (batteryPct >= 0) centerText((String(batteryPct) + "%" + (charging ? "+" : "")).c_str(), 60, 1, 0xFFFF);
  bool on = linked() || (havePacket && millis() - lastPacket < PIP_MOOD_TIMEOUT_MS);   // green dot: in touch with the PC
  gfx->fillCircle(205, 90, 6, C(0x1c2a24)); gfx->fillCircle(205, 90, 4, on ? C(0x7cf0b0) : C(0x8a948f));
  char st_[30]; snprintf(st_, sizeof(st_), "%s  %d near", scanMode ? "SCAN" : "HOME", Detect::nearbyNow(300000));
  centerText(st_, 408, 1, scanMode ? C(0xf5d547) : C(0x7cf0b0));
  Lines l = wrap(s, 28); size_t part = l.size() > 2 ? (millis() / 3000) % ((l.size() + 1) / 2) : 0;   // long sayings take turns, two lines at a time
  for (size_t i = part * 2, y = 434; i < l.size() && i < part * 2 + 2; i++, y += 22) centerText(l[i].c_str(), y, 1, 0xFFFF);
  gfx->flush();
}

// ---------- jokes and waving ----------
uint8_t told[COUNT(JOKES)] = {};
void playJoke(const String &a, const String &b) { goHome(); mood(CURIOUS, 5); say(a, 5); later(4500, [b] { mood(BIG, 7); say(b, 7); }); }
void tellJoke() {
  auto own = [] {
    int left = 0; for (uint8_t t : told) left += !t;
    if (!left) { playJoke("I'm out of new jokes!", "Ask Claude to teach me more."); return; }
    int k = rnd(left); for (int i = 0; i < COUNT(JOKES); i++) if (!told[i] && !k--) { told[i] = 1; prefs.putBytes("told", told, sizeof(told)); playJoke(JOKES[i][0], JOKES[i][1]); return; }
  };
  if (!linked()) { own(); return; }
  goHome(); say("Hmm, let me think...", 5);
  api("/api/joke", [own](int code, const String &r) { if (code == 200) playJoke(plain(jstr(jget(r.c_str(), "setup"))), plain(jstr(jget(r.c_str(), "punch")))); else own(); }, "{}");
}
void wave() { goHome(); if (linked()) api("/api/wave", nullptr, "{}"); react(WINK, "Hi! I see you waving!", 4); }

// ---------- outfits, colours and backgrounds: changed here, they change on the PC too ----------
void setSkin(const String &id) {
  cfg.skin = mirror.skin = id; prefs.putString("skin", id); if (linked()) api("/api/skin", nullptr, "{\"id\":" + jq(id) + "}"); nextState = millis() + 2500;
  int k = skinNamed(id); react(BIG, k < 0 ? "It's me, Pip! Minty fresh." : SKIN_DEFS[k].say, 4);
}
void setOutfit(const String &id) {
  cfg.outfit = mirror.outfit = id; prefs.putString("outfit", id); if (linked()) api("/api/outfit", nullptr, "{\"id\":" + jq(id) + "}"); nextState = millis() + 2500;
  say(id.length() ? "Ooh, how do I look?" : "Back to my natural fluff!", 4);
}
void coloursPage() {
  heading("Colours"); if (card("Pip", "", cfg.skin == "", 0x6cc79a)) setSkin("");
  for (auto &k : SKIN_DEFS) if (card(k.name, "", cfg.skin == k.id, k.stripes ? 0x8f6bd6 : k.body[0])) setSkin(k.id);
}
void outfitsPage() {
  heading("Outfits"); if (btn("Colours", 1)) go(coloursPage);
  if (card("Nude", "", cfg.outfit == "")) setOutfit("");
  for (auto &o : OUTFITS) if (card(o.name, "", cfg.outfit == o.id)) setOutfit(o.id);
  para("Every outfit fits every colour. On holidays Pip wears that day's outfit.");
}
void backgroundsPage() {
  heading("Backgrounds");
  auto use = [](const String &id) {
    cfg.bg = mirror.background = id; mirror.bg = id == "auto" || id == "live" ? "" : id; prefs.putString("bg", id); if (linked()) api("/api/background", nullptr, "{\"id\":" + jq(id) + "}"); nextState = millis() + 2500;
    say(id == "live" ? linked() ? "Checking the sky where you are..." : "I need my PC link to see the real weather." : "Ooh, nice view!", 4);
  };
  if (card("Auto", "Follows Pip's mood", cfg.bg == "auto")) use("auto");
  if (card("Live weather", "Real weather, from Pip on your PC", cfg.bg == "live")) use("live");
  for (auto id : BG_IDS) if (card(cap(id), "", cfg.bg == id)) use(id);
}

// ---------- things that need Pip on the PC ----------
void linkPage();
bool needPc(const char *what) {                  // true if the PC link isn't up, after saying so
  if (linked()) return false;
  para(!paired() ? String(what) + " from Pip on your PC. Link the watch to him first." : linkRefused ? "The PC didn't accept the code. Link again." : WiFi.status() != WL_CONNECTED ? scanMode ? "Scan mode has left your Wi-Fi. Hold BOOT for Home mode." : "Not on Wi-Fi right now." : "I can't reach the PC. Is Pip running there, with Phone link on?");
  if (btn("Link to my PC", 1)) go(linkPage);
  return true;
}

// ---------- food and gas ----------
struct Place { String name, extra, price; double km, lat, lon; };
struct { std::vector<Place> list; String kind, source, error; bool busy = false; int tries = 0, id = 0; } pl;
void loadPlaces(int id) {
  api("/api/places?kind=" + pl.kind, [id](int code, const String &r) {
    if (id != pl.id) return; const char *j = r.c_str();
    if (code == 200 && jtrue(jget(j, "pending")) && pl.tries++ < 40) { later(2000, [id] { if (id == pl.id) loadPlaces(id); }); return; }
    pl.busy = false; pl.error = code != 200 ? "net" : jstr(jget(j, "error")); pl.source = plain(jstr(jget(j, "source"))); pl.list.clear();
    if (code == 200 && !pl.error.length() && jtrue(jget(j, "pending"))) pl.error = "slow";
    for (const char *p = jfirst(jget(j, "places")); p; p = jnext(p)) pl.list.push_back({plain(jstr(jget(p, "name"))), plain(jstr(jget(p, "extra"))), plain(jstr(jget(p, "price"))), jnum(jget(p, "km")), jnum(jget(p, "lat")), jnum(jget(p, "lon"))});
  });
}
void fetchPlaces() { pl.busy = true; pl.tries = 0; pl.error = ""; pl.list.clear(); loadPlaces(++pl.id); }
String qrText; std::vector<String> qrRows;
void qrDraw(esp_qrcode_handle_t h) { int n = esp_qrcode_get_size(h); qrRows.clear(); for (int y = 0; y < n; y++) { String r; for (int x = 0; x < n; x++) r += esp_qrcode_get_module(h, x, y) ? '#' : '.'; qrRows.push_back(r); } }
void qrMake(const String &t) { qrRows.clear(); esp_qrcode_config_t c = {}; c.display_func = qrDraw; c.max_qrcode_version = 12; c.qrcode_ecc_level = ESP_QRCODE_ECC_LOW; esp_qrcode_generate(&c, t.c_str()); }
void placePage(Place p) {
  heading(p.name); para(String(p.km, 1) + " km away" + (p.extra.length() ? ", " + p.extra : String("")) + (p.price.length() ? "\n" + p.price : String("")));
  if (pl.kind == "gas" && btn("Set the price I saw", 1)) ask("Cents per litre, like 154.9", "", 7, [p](String v) {
    double n = v.toDouble(); if (n > 0 && n < 20) n *= 100; if (n < 30 || n > 500) { say("Hmm, try something like 154.9", 4); return; }
    api("/api/gasprice", [p, n](int code, const String &) { say(code == 200 ? "Got it! " + String(n, 1) + " at " + p.name : String("I couldn't save that. Is Pip on the PC up to date?"), 4); if (code == 200) { back(); fetchPlaces(); } },
        "{\"name\":" + jq(p.name) + ",\"lat\":" + String(p.lat, 6) + ",\"lon\":" + String(p.lon, 6) + ",\"price\":" + String(n, 1) + "}");
  }, false, nullptr, true);
  para("Scan with your phone for directions:"); int n = qrRows.size();
  if (n && visible(cy, 300)) { int k = 280 / (n + 4), s = k * (n + 4), x = 205 - s / 2; gfx->fillRect(x, cy, s, s, 0xFFFF); for (int y = 0; y < n; y++) for (int i = 0; i < n; i++) if (qrRows[y][i] == '#') gfx->fillRect(x + (i + 2) * k, cy + (y + 2) * k, k, k, 0); }
  cy += 296;
}
void placesPage() {
  heading(pl.kind == "gas" ? "Gas nearby" : "Food nearby"); if (needPc("This comes")) return;
  if (pl.busy) { para("Sniffing around..."); return; }
  if (pl.error.length()) { para(pl.error == "nolocation" ? "Pip doesn't know where you are. Set a location on the PC." : "Couldn't search right now. Try again in a minute."); if (btn("Try again", 1)) fetchPlaces(); return; }
  if (pl.list.empty()) para("Nothing found within 5 km.");
  for (auto &p : pl.list) if (card(p.name, String(p.km, 1) + " km" + (p.extra.length() ? ", " + p.extra : String("")) + (p.price.length() ? "\n" + p.price : String("")))) {
    qrMake("https://www.google.com/maps/dir/?api=1&destination=" + String(p.lat, 6) + "," + String(p.lon, 6)); Place c = p; go([c] { placePage(c); }); return;
  }
  if (pl.source.length()) para("Near " + pl.source);
}
void showPlaces(const char *kind) { pl.kind = kind; go(placesPage); if (linked()) fetchPlaces(); }

// ---------- friends: the other widgets Pip chats with ----------
struct Friend { String name, status, said; bool allowed, share; };
struct { std::vector<Friend> list; bool loaded = false, old = false; } fr;
void loadFriends() {
  friendsAt = millis();
  api("/api/friends", [](int code, const String &r) {
    if (code == 404) { fr.old = true; return; } if (code != 200) return;
    fr.old = false; fr.loaded = true; fr.list.clear();
    for (const char *p = jfirst(jget(r.c_str(), "friends")); p; p = jnext(p)) fr.list.push_back({plain(jstr(jget(p, "name"))), jstr(jget(p, "status")), plain(jstr(jget(p, "said"))), jtrue(jget(p, "enabled")), jtrue(jget(p, "share"))});
  });
}
void friendsPage() {
  heading("Friends"); if (needPc("Friends' news comes")) return;
  if (millis() - friendsAt > 8000) loadFriends();
  if (fr.old) { para("Pip on your PC needs a restart to share his friends."); return; }
  if (!fr.loaded) { para("Asking around..."); return; }
  if (fr.list.empty()) para("No friends yet. Add one on the PC: Pip's menu > Friends > Add a friend.");
  for (auto &f : fr.list) {
    String s = !f.allowed ? String("not allowed") : f.status == "ok" ? f.said.length() ? f.said : String("linked") : f.status == "off" ? String("sharing is paused") : f.status.length() ? String("can't reach it") : String("checking...");
    if (card(f.name, s + (f.share ? "\nPip shares his mood" : ""), -1, !f.allowed ? 0x7a8390 : f.status == "ok" ? 0x7cf0b0 : 0xf2a541) && f.said.length()) { goHome(); react(CURIOUS, f.name + ": " + f.said, 8); return; }
  }
  para("Tap a friend and Pip passes on their news. Adding friends, allowing them and sharing his mood stay on the PC, where their keys are kept.");
}

// ---------- Guard: the PC's security report ----------
struct Issue { String level, say, detail; };
struct { std::vector<Issue> list; String checked, error; bool on = false, any = false, loaded = false, busy = false; } gd;
void loadGuard(const String &before = "", int tries = 0) {
  api("/api/guard", [before, tries](int code, const String &r) {
    if (code != 200) { gd.busy = false; return; }
    const char *j = r.c_str(), *g = jws(jget(j, "guard")); gd.on = jtrue(jget(j, "on")); gd.any = g && *g == '{'; gd.error = plain(jstr(jget(g, "error"))); gd.checked = jstr(jget(g, "checked")); gd.loaded = true; gd.list.clear();
    for (const char *p = jfirst(jget(g, "issues")); p; p = jnext(p)) gd.list.push_back({jstr(jget(p, "level")), plain(jstr(jget(p, "say"))), plain(jstr(jget(p, "detail")))});
    if (gd.busy && gd.checked == before && tries < 25) later(2000, [before, tries] { loadGuard(before, tries + 1); }); else gd.busy = false;
  });
}
void guardPage() {
  heading("Pip-Guard (your PC)"); if (needPc("The security report comes")) return;
  if (!gd.loaded) { para("Asking the PC..."); return; }
  if (!gd.on) para("Guard is off on the PC. Turn it on from Pip's Guard menu there.");
  else if (!gd.any) para("Pip hasn't checked yet.");
  else if (gd.error.length()) para("Pip tripped while checking: " + gd.error, WARN);
  else {
    int loud = 0; for (auto &i : gd.list) loud += i.level != "info";
    para(loud ? "Grrr! " + String(loud) + (loud > 1 ? " things to look at." : " thing to look at.") : String("All clear! Pip didn't sniff out anything wrong."), loud ? WARN : 0x7cf0b0);
    para("Checked " + agoText(gd.checked));
    for (auto &i : gd.list) card(i.say, i.detail, -1, i.level == "high" ? 0xe8605a : i.level == "info" ? 0x8fb3a4 : 0xf2a541);
  }
  if (gd.on && btn(gd.busy ? "Checking..." : "Check now", 1, !gd.busy)) { gd.busy = true; String b = gd.checked; api("/api/gadgets/scan", nullptr, "{}"); later(2000, [b] { loadGuard(b); }); }
  if (toggle("Growl at trouble", !cfg.mute, "On this watch")) { cfg.mute = !cfg.mute; prefs.putBool("mute", cfg.mute); }
  if (btn("Hear Pip growl")) { react(GUARD, "Grrrrr!", 3); growl(true); }
  para("Turning Guard on or off, and marking changes as safe, stay on the PC on purpose.");
}

// ---------- gadgets nearby: what the watch hears, and what the house hears (thermostat, watering timer and PC, joined by Pip on the PC) ----------
struct Hears { String name; int rssi; };
struct Heard { String label, what, via, last, quiet, by; int rssi; bool now, known; std::vector<Hears> hears; };
struct { std::vector<Heard> list; String checked, places; bool pc = false, busy = false, loaded = false, asking = false, failed = false; uint32_t askedAt = 0, at = 0, serial = 0; } gg;   // at: when the list came
void bars(int x, int y, int rssi, uint32_t col) { if (!visible(y, 20)) return; int n = rssi > -55 ? 4 : rssi > -67 ? 3 : rssi > -78 ? 2 : 1; for (int i = 0; i < 4; i++) gfx->fillRect(x + i * 8, y + 14 - i * 4, 6, 4 + i * 4, C(i < n ? col : 0x3a4a44)); }
void loadGadgets(const String &before = "", int tries = 0) {
  gg.asking = true; gg.askedAt = millis() | 1;
  api("/api/house", [before, tries](int code, const String &r) {
    gg.asking = false; gg.failed = code != 200; if (code != 200) { gg.busy = false; return; }
    const char *j = r.c_str(); gg.checked = jstr(jget(j, "checked")); gg.loaded = true; gg.at = millis(); gg.serial++; gg.list.clear();
    gg.places = "";
    for (const char *p = jfirst(jget(j, "places")); p; p = jnext(p)) gg.places += (gg.places.length() ? ", " : "") + plain(jstr(jget(p, "name"))) + (jtrue(jget(p, "ok")) ? "" : " (no answer)");
    for (const char *p = jfirst(jget(j, "nearby")); p; p = jnext(p)) {
      std::vector<Hears> hears; String by; for (const char *q = jfirst(jget(p, "by")); q; q = jnext(q)) { hears.push_back({plain(jstr(jget(q, "name"))), (int)jnum(jget(q, "rssi"))}); by += (by.length() ? ", " : "") + plain(jstr(jget(q, "name"))) + " " + String((int)jnum(jget(q, "rssi"))); }
      gg.list.push_back({plain(jstr(jget(p, "label"))), plain(jstr(jget(p, "what"))), jstr(jget(p, "via")), jstr(jget(p, "last")), plain(jstr(jget(p, "quiet"))), by, (int)jnum(jget(p, "rssi")), jtrue(jget(p, "now")), jtrue(jget(p, "known")), hears});
    }
    if (gg.busy && gg.checked == before && tries < 25) later(2000, [before, tries] { loadGadgets(before, tries + 1); }); else gg.busy = false;
  });
}
void houseList() {
  if (needPc("This list comes")) return;
  if (btn(gg.busy ? "Ears up! Listening..." : "Refresh", 1, !gg.busy)) { gg.busy = true; String b = gg.checked; api("/api/gadgets/scan", nullptr, "{}"); later(2000, [b] { loadGadgets(b); }); }
  if (gg.checked.length()) para("Listened " + agoText(gg.checked));
  if (gg.places.length()) para("Ears: " + gg.places);
  if (gg.loaded && gg.list.empty()) para("No gadgets in the last hour.");
  for (auto &h : gg.list) { int y = cy; uint32_t c = h.now ? h.known ? 0x7cf0b0 : 0xf08a7a : 0x5a6a64; card(h.label + (h.known || h.quiet.length() ? "" : " (new)"), (h.what.length() ? h.what + "\n" : String("")) + h.by + " dBm\n" + agoText(h.last) + ", " + h.via + (h.quiet.length() ? ", " + h.quiet : String("")), -1, c, h.now ? INK : MUTED); bars(350, y + 10, h.rssi, c); }
}
void gadgetsPage() {
  heading("Gadgets nearby");
  if (btn("Radar", 1)) { openRadar(); return; }
  if (btnAt(14, cy, 187, 46, "Watch hears", gg.pc ? 0 : 2)) gg.pc = false;
  if (btnAt(209, cy, 187, 46, "House hears", gg.pc ? 2 : 0)) { gg.pc = true; if (linked()) loadGadgets(); }
  cy += 56;
  if (gg.pc) { houseList(); return; }
  static bool busy = false;
  if (btn(busy ? "Ears up! Listening..." : "Refresh", 1, !busy)) { busy = true; say("Ears up! Listening...", 4); later(5000, [] { busy = false; int n = Detect::nearbyNow(10000); say(n ? "I can hear " + String(n) + " right now." : String("All quiet right now."), 4); }); }
  para(scanMode ? "Scan mode: hearing every Wi-Fi channel." : "Home mode: Bluetooth and your Wi-Fi's channel. Scan mode hears more.");
  std::vector<int> order; for (int i = 0; i < Detect::count(); i++) order.push_back(i);
  std::sort(order.begin(), order.end(), [](int a, int b) { auto &x = Detect::at(a), &y = Detect::at(b); bool nx = millis() - x.last < 60000, ny = millis() - y.last < 60000; return nx != ny ? nx : x.rssi > y.rssi; });
  para(order.empty() ? "Nothing yet! Pip is listening..." : "Tap one to track it on the watch face.");
  for (int i : order) {
    const Catch &c = Detect::at(i); char age[8]; ageText(millis() - c.last, age, sizeof(age)); bool now = millis() - c.last < 60000; int y = cy; uint32_t col = now ? Detect::typeColor(c.type) : 0x5a6a64;
    bool hit = card(String(Detect::typeLabel(c.type)) + (tracked(c.mac, c.type) ? " (tracked)" : ""), plain(c.what) + "\n" + c.rssi + " dBm, " + age + " ago\n" + (c.ble ? "Bluetooth" : "Wi-Fi") + (Detect::alarms(c.type) ? "" : ", not a worry"), -1, col, now ? INK : MUTED); bars(350, y + 10, c.rssi, col);
    if (hit) { trackCatch(c); faceGo(); return; }
  }
}

// ---------- saved stories and poems ----------
Lines storyFiles;
void listStories() { storyFiles.clear(); if (!disk) return; File d = FFat.open("/stories"); if (!d) return; File f; while ((f = d.openNextFile())) { storyFiles.push_back(f.name()); f.close(); } std::sort(storyFiles.begin(), storyFiles.end(), [](const String &a, const String &b) { return a > b; }); }
void storiesPage() {
  heading("Saved stories"); if (storyFiles.empty()) para("Nothing saved yet. Play One-word story or Haiku & poems!");
  for (auto &n : storyFiles) {
    String title = n; title.replace(".txt", "");
    if (card(title)) {
      String name = n, path = "/stories/" + n, body; File f = FFat.open(path); if (f) { body = f.readString(); f.close(); }
      go([body, path] { para(body, INK); static String sure; if (btn(sure == path ? "Tap again to delete it" : "Delete")) { if (sure == path) { FFat.remove(path); sure = ""; listStories(); back(); } else sure = path; } });
      return;
    }
  }
}

// ---------- Wi-Fi, PC link and settings ----------
void joinWifi() { WiFi.disconnect(); WiFi.begin(cfg.ssid.c_str(), cfg.pass.c_str()); }
void wifiPage() {
  heading("Wi-Fi"); if (scanMode) { para("Scan mode is on, so the watch has left your Wi-Fi. Switch to Home mode first."); if (btn("Home mode", 1)) setScan(false); return; }
  bool on = WiFi.status() == WL_CONNECTED;
  para(on ? "Connected to " + plain(WiFi.SSID()) + " (" + WiFi.RSSI() + " dBm)" : cfg.ssid.length() ? "Trying " + plain(cfg.ssid) + "..." : String("Not set up yet."), on ? 0x7cf0b0 : GOLD);
  int n = WiFi.scanComplete(); if (n >= 0 || n == WIFI_SCAN_FAILED) { if (scanning && n == WIFI_SCAN_FAILED) scanning = false; }
  if (btn(n == WIFI_SCAN_RUNNING ? "Looking..." : "Find networks", 1, n != WIFI_SCAN_RUNNING)) { if (!on) WiFi.disconnect(); WiFi.scanDelete(); WiFi.scanNetworks(true); scanning = true; return; }
  Lines seen;
  for (int i = 0; i < n && i < 25; i++) {
    String s = WiFi.SSID(i); if (!s.length() || std::find(seen.begin(), seen.end(), s) != seen.end()) continue; seen.push_back(s); bool open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    if (card(plain(s), String(WiFi.RSSI(i)) + " dBm" + (open ? ", no password" : ""))) {
      auto save = [s](String pw) { cfg.ssid = s; cfg.pass = pw; prefs.putString("ssid", s); prefs.putString("pass", pw); joinWifi(); say("Joining " + plain(s) + "...", 4); toTop(); };
      if (open) save(""); else ask("Password for " + plain(s), "", 63, save, true); return;
    }
  }
  if (btn("Hidden network...")) ask("Network name", "", 32, [](String s) { if (s.length()) ask("Password (blank if none)", "", 63, [s](String pw) { cfg.ssid = s; cfg.pass = pw; prefs.putString("ssid", s); prefs.putString("pass", pw); joinWifi(); }, true); });
  para("2.4 GHz networks only. The password is kept on the watch.");
}
String linkMsg;
void tryLink(const String &ip) {
  ask("The 6-digit code from the PC", "", 6, [ip](String code) {
    if (code.length() != 6) { linkMsg = "The code is 6 digits."; return; } linkMsg = "Saying hi to the PC...";
    askPc(ip, code, "/api/state", "", [ip, code](int r, const String &) {
      if (r == 200) { cfg.pcIp = ip; cfg.pcKey = code; prefs.putString("pcip", ip); prefs.putString("pckey", code); linkOkAt = millis(); linkRefused = false; nextState = 0; linkMsg = "Linked!"; react(BIG, "Hello, other me!", 4); }
      else linkMsg = r == 401 ? "That code didn't work. Check it on your PC." : "Can't reach Pip there. Is Phone link on, and are both on the same Wi-Fi?";
    });
  }, false, nullptr, true);
}
void linkPage() {
  heading("Link to my PC"); if (linkMsg.length()) para(linkMsg, GOLD);
  if (linked()) para("Linked to Pip at " + cfg.pcIp + ".", 0x7cf0b0);
  if (WiFi.status() != WL_CONNECTED) { para("The watch needs your home Wi-Fi first."); if (btn("Set up Wi-Fi", 1)) go(wifiPage); return; }
  para("On the PC: right-click Pip > Phone link... It shows an address and a 6-digit code.");
  String heard = havePacket ? udp.remoteIP().toString() : String(""); IPAddress a; static String found; if (heard.length() && a.fromString(heard) && homeAddress(a)) found = heard;
  if (found.length() && btn("Pip at " + found, 1)) { linkMsg = ""; tryLink(found); return; }
  String mine = WiFi.localIP().toString();
  if (btn("Type the PC's address", found.length() ? 0 : 1)) ask("Address, like " + mine.substring(0, mine.lastIndexOf('.') + 1) + "20", cfg.pcIp.length() ? cfg.pcIp : mine.substring(0, mine.lastIndexOf('.') + 1), 15, [](String v) { IPAddress i; if (i.fromString(v) && homeAddress(i)) tryLink(v); else linkMsg = "That isn't a home address. It looks like 192.168.1.20"; }, false, nullptr, true);
  if (paired() && btn("Forget this PC")) { cfg.pcKey = cfg.pcIp = ""; prefs.remove("pckey"); prefs.remove("pcip"); linkOkAt = 0; linkMsg = "Forgotten."; }
}
void showBright() { ((Arduino_CO5300 *)panel)->setBrightness(cfg.bright); }
void settingsPage() {
  heading("Settings"); if (card("Wi-Fi", WiFi.status() == WL_CONNECTED ? plain(WiFi.SSID()) : String("Not connected"))) go(wifiPage);
  if (card("Link to my PC", linked() ? "Linked" : paired() ? "Can't reach it right now" : "Not linked")) go(linkPage);
  int b = btnRow({"Dimmer", "Light " + String((cfg.bright * 100 + 127) / 255) + "%", "Brighter"}, -1, 2); if (b == 0 || b == 2) { cfg.bright = max(30, min(255, cfg.bright + (b ? 25 : -25))); prefs.putInt("bright", cfg.bright); showBright(); }
  if (toggle("Low power when idle", cfg.dim, "The watch face, after a minute on battery")) { cfg.dim = !cfg.dim; prefs.putBool("dim", cfg.dim); }
  if (toggle("Rock out to Spotify", cfg.dance, "When Pip dances on the PC")) { cfg.dance = !cfg.dance; prefs.putBool("dance", cfg.dance); }
  if (toggle("Gadget alerts", cfg.alerts, "Jump up when a new one is near")) { cfg.alerts = !cfg.alerts; prefs.putBool("alerts", cfg.alerts); }
  if (toggle("Growl", !cfg.mute, "Out loud, for alerts")) { cfg.mute = !cfg.mute; prefs.putBool("mute", cfg.mute); }
  if (toggle("Scan mode", scanMode, "Hears every Wi-Fi channel, but leaves your Wi-Fi")) setScan(!scanMode);
  para(batteryPct >= 0 ? "Battery " + String(batteryPct) + "%" + (charging ? ", charging" : "") : String("No battery reading"));
}

// ---------- menus ----------
void gamesPage() {
  heading("Games");
  int r = btnRow({"Q20", "Hangman"}, -1, 0, 62); if (r == 0) { go(q20Page); q20Load(); } if (r == 1) startHangman();
  r = btnRow({"One-word story", "Haiku & poems"}, -1, 0, 62); if (r == 0) go(storySetup); if (r == 1) go(poemSetup);
  r = btnRow({"Dice", "Letters", "Magic"}, -1, 0, 62); if (r == 0) go(dicePage); if (r == 1) go(lettersPage); if (r == 2) go(magicPage);
  r = btnRow({"Yacht", "10,000"}, -1, 0, 62); if (r == 0) go(yachtSetup); if (r == 1) go(tenSetup);
  if (btn("Saved stories")) { listStories(); go(storiesPage); }
}
void menuPage() {
  int r = btnRow({"Tell me a joke", "Games"}, -1, 0, 62); if (r == 0) { tellJoke(); return; } if (r == 1) go(gamesPage);
  r = btnRow({"Food nearby", "Gas nearby"}, -1, 0, 62); if (r == 0) showPlaces("food"); if (r == 1) showPlaces("gas");
  r = btnRow({"Outfits", "Back-grounds"}, -1, 0, 62); if (r == 0) go(outfitsPage); if (r == 1) go(backgroundsPage);
  r = btnRow({"Friends", "Wave at Pip"}, -1, 0, 62); if (r == 0) { go(friendsPage); friendsAt = 0; if (linked()) loadFriends(); } if (r == 1) { wave(); return; }
  r = btnRow({"Guard", "Gadgets"}, -1, 0, 62); if (r == 0) { go(guardPage); if (linked()) loadGuard(); } if (r == 1) go(gadgetsPage);
  r = btnRow({"Settings", "Low power"}, -1, 0, 62); if (r == 0) go(settingsPage); if (r == 1) faceGo();
}

void pageScreen() {
  Page &pg = pages.back(); Fn fn = pg.fn; bool full = pg.full; size_t depth = pages.size();
  gfx->fillScreen(C(PAGE));
  if (full) { fixedArea = true; fn(); fixedArea = false; tapX = -1; gfx->flush(); return; }
  int top = VIEW_T + 8 - pg.scroll; cy = top; fn();
  if (pages.size() == depth) { int most = max(0, cy - top + 8 - (VIEW_B - VIEW_T)); Page &p2 = pages.back(); if (p2.scroll > most) { p2.scroll = most; dirty = true; } }
  fixedArea = true;
  gfx->fillRect(0, 0, 410, VIEW_T, C(0x0b1712)); gfx->fillRect(0, VIEW_B, 410, 502 - VIEW_B, C(0x0b1712));
  Mood m; String s; currentLook(m, s); P = 3; X0 = 22; Y0 = 14; mini = true; drawPip(m, frameNo); mini = false; P = 12; X0 = 13; Y0 = 108;
  gfx->fillRoundRect(128, 14, 256, 78, 12, C(0xf4fbf7)); gfx->fillTriangle(120, 52, 130, 44, 130, 60, C(0xf4fbf7));
  int size = 2; Lines l = wrap(s, 20); if (l.size() > 3) { size = 1; l = wrap(s, 40); }
  int y = 14 + (78 - (int)min(l.size(), (size_t)7) * 10 * size) / 2; for (size_t i = 0; i < l.size() && i < 7; i++) { text(l[i], 138, y, size, 0x1f3a2e); y += 10 * size; }
  if (btnAt(44, 448, 156, 46, "Back")) back(); if (btnAt(210, 448, 156, 46, "Pip")) goHome();
  fixedArea = false; tapX = -1; gfx->flush();
}

// ---------- start and loop ----------
#ifdef PIP_SELFTEST
#include "selftest.h"
#endif
String growledFor;
void setup() {
  Serial.begin(115200); Serial.setTxTimeoutMs(5);   // don't wait around when no computer is listening
  bool screenOk = gfx->begin(); buildMask(); gfx->fillScreen(0); centerText("Pip is waking up...", SCR_H / 2 - 8, 1, C(0xb8c4bd)); gfx->flush();
  pinMode(PIN_BOOT, INPUT_PULLUP); prefs.begin("pip", false); loadSettings(); prefs.getBytes("told", told, sizeof(told)); showBright();
  touchBegin(); tapQ = xQueueCreate(8, sizeof(TapAt)); askQ = xQueueCreate(12, sizeof(Ask *)); replyQ = xQueueCreate(12, sizeof(Ask *));
  disk = FFat.begin(true);
  WiFi.mode(WIFI_STA); WiFi.setAutoReconnect(true); if (cfg.ssid.length()) WiFi.begin(cfg.ssid.c_str(), cfg.pass.c_str());
  configTzTime(PIP_TZ, "pool.ntp.org", "time.nist.gov"); udp.begin(PIP_PORT);
  scanMode = prefs.getBool("scan", false); Detect::begin(false);
  if (touchOk) xTaskCreatePinnedToCore(touchTask, "touch", 4096, nullptr, 3, nullptr, 1);
  xTaskCreatePinnedToCore(netTask, "net", 8192, nullptr, 1, nullptr, 0);
  lastTouch = millis();
  Serial.printf("Pip: board %d, screen %s, touch %s, files %s, PSRAM %u KB, reset reason %d\n", PIP_BOARD, screenOk ? "ok" : "FAILED", touchOk ? "ok" : "not found", disk ? "ok" : "FAILED", (unsigned)(ESP.getPsramSize() / 1024), (int)esp_reset_reason());
}
void bootButton() {                              // press: gadgets, or back. hold: Scan <-> Home
  static uint32_t at = 0; static bool held = false; bool p = digitalRead(PIN_BOOT) == LOW;
  if (p && !at) { at = millis(); held = false; lastTouch = millis(); if (saving && alertUntil < millis()) { faceLeave(); held = true; } }
  if (p && at && !held && millis() - at > 900) { held = true; setScan(!scanMode); say(scanMode ? "Scan mode: hearing everything!" : "Home mode: back on your Wi-Fi.", 4); }
  if (!p && at) { if (!held && millis() - at > 20) { if (alertUntil > millis()) alertUntil = 0; else if (pages.empty()) go(gadgetsPage); else back(); dirty = true; } at = 0; }
}
void loop() {
  static uint32_t lastFrame = 0, beat = 0, drawMs = 0;
  readPackets(); bootButton(); Detect::loop(); runReplies(); runLaters(); pollState(); pollBattery();
  if (scanMode && !scanApplied) { struct tm t; if (getLocalTime(&t, 0) || millis() > 20000) { Detect::setScanMode(true); scanApplied = true; } }
  Catch c;
  if (alertUntil < millis() && Detect::popAlert(c) && cfg.alerts) { alertNow = c; alertUntil = millis() + 8000; lastTouch = millis(); growl(); }
  if (linked() && mirror.mood == "guard") { if (mirror.say != growledFor) { growledFor = mirror.say; lastTouch = millis(); growl(); } } else if (linked()) growledFor = "";
  bool idle = cfg.dim && !plugged && millis() - lastTouch > 60000 && alertUntil < millis();   // save the battery
  if (idle && !saving && (!radarOpen || millis() - lastTouch > 300000)) faceGo();   // the radar only dims at first, so you can keep turning
  asleep = idle && !saving; facePower(alertUntil > millis());
  if (radarOpen && !radarShowing()) closeRadar();
  listenSync(); if (saving) { faceStep(); if (faceEvery() < 900 && !dirty && millis() - lastFrame > faceEvery()) dirty = true; }
#ifdef PIP_SELFTEST
  selfTest();
#endif
  int d = dragBy.exchange(0), s = swipe.exchange(0); TapAt t;
  if (saving) { if (s && alertUntil < millis()) faceLeave(); d = s = 0; }
  if (d && !pages.empty() && !pages.back().full) { pages.back().scroll = max(0, pages.back().scroll - d); dirty = true; }
  if (s > 0 && !pages.empty()) back();
  if (tapX < 0 && xQueueReceive(tapQ, &t, 0)) {
    if (alertUntil > millis()) alertUntil = 0; else if (saving) faceTap(t.x, t.y); else if (pages.empty()) go(menuPage); else { tapX = t.x; tapY = t.y; }
    dirty = true;
  }
  if (radarShowing() && millis() - lastFrame > 160) dirty = true;
  bool jamming = !saving && pages.empty() && linked() && mirror.mood == "jam" && cfg.dance;
  uint32_t every = jamming ? 160 : saving && alertUntil < millis() ? faceEvery() : 320;
  if (dirty || millis() - lastFrame >= every) {
    bool tick = millis() - lastFrame >= every; if (tick) { lastFrame = millis(); frameNo++; if (linked() && mirror.mood == "jam") jamStep(frameNo); }
    dirty = false; uint32_t t0 = millis(); updateLook();
    if (alertUntil > millis()) { P = 12; X0 = 13; Y0 = 108; mini = false; drawAlert(frameNo); } else if (saving) faceScreen(); else if (pages.empty()) homeScreen(); else pageScreen();
    drawMs = millis() - t0;
  }
  if (millis() - beat > 10000) {
    beat = millis(); Serial.printf("Pip: up %lu s, frame %lu ms, free %u KB (lowest %u), Wi-Fi %s, PC %s, %s, %d gadgets, battery %d\n", (unsigned long)(millis() / 1000), (unsigned long)drawMs, (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMinFreeHeap() / 1024),
      WiFi.status() == WL_CONNECTED ? "on" : "off", linked() ? "linked" : paired() ? "away" : "not paired", scanMode ? "SCAN" : "HOME", Detect::count(), batteryPct);
  }
  delay(saving && !motionOn ? 30 : 5);
}
