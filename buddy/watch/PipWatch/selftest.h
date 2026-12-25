// Only in test builds (add an empty selftest-on.h beside this file; it replaces the PC link): a computer on the USB cable can tap, take screenshots and stand in for the PC.
// Lines in: T x y | S | B | D n | K text | L | U | N | G. Never part of the firmware you use.
#pragma once
std::vector<Ask *> waiting;
void testAsk(Ask *a) { static int id = 0; a->code = ++id; waiting.push_back(a); Serial.printf("ASK %d %s\t%s\n", a->code, a->path.c_str(), a->body.c_str()); }
#define CHECK(x) do { bool ok_ = (x); n++; if (!ok_) { bad++; Serial.printf("FAIL %s\n", #x); } } while (0)
void unitTests() {
  int n = 0, bad = 0;
  auto y = [](int k, std::vector<int> d, bool j = false) { return yScore(k, d.data(), j); };
  CHECK(y(0, {1,1,2,3,4}) == 2); CHECK(y(5, {6,6,6,1,2}) == 18); CHECK(y(6, {3,3,3,1,2}) == 12); CHECK(y(7, {3,3,3,1,2}) == 0); CHECK(y(7, {2,2,2,2,5}) == 13);
  CHECK(y(8, {2,2,3,3,3}) == 25); CHECK(y(8, {3,3,3,3,3}) == 0); CHECK(y(8, {3,3,3,3,3}, true) == 25); CHECK(y(9, {1,2,3,4,6}) == 30); CHECK(y(9, {1,2,3,5,6}) == 0);
  CHECK(y(10, {2,3,4,5,6}) == 40); CHECK(y(10, {1,2,3,4,6}) == 0); CHECK(y(11, {4,4,4,4,4}) == 50); CHECK(y(12, {1,2,3,4,6}) == 16);
  CHECK(tScore({1}) == 100); CHECK(tScore({5,5}) == 100); CHECK(tScore({2}) == 0); CHECK(tScore({1,1,1}) == 1000); CHECK(tScore({2,2,2,2}) == 400); CHECK(tScore({2,2,2,2,2}) == 800);
  CHECK(tScore({1,2,3,4,5,6}) == 1500); CHECK(tScore({2,2,3,3,4,4}) == 1000); CHECK(tScore({5,5,5,2}) == 0); CHECK(tScore({5,5,5,1}) == 600); CHECK(tBest({2,3,4,6}) == 0);
  CHECK(syllables("the quiet cloud") == 4); CHECK(syllables("an old silent pond") == 5); CHECK(rhymeKey("kite") == "night"); CHECK(rhymeKey("Night") == rhymeKey("light")); CHECK(lastWord("hello there, world!") == "world");
  pm.form = 3; pm.topic = ""; pm.lines = {"the moon is bright"}; CHECK(poemRule().rhyme == "bright"); CHECK(poemRule().target == 8); { String l = pipLine(poemRule()); CHECK(rhymeKey(lastWord(l)) == "night"); Serial.println("poem: " + l); }
  pm.form = 0; pm.lines.clear(); int fit = 0; for (int i = 0; i < 20; i++) fit += syllables(pipLine(poemRule())) == 5; CHECK(fit >= 18);
  st.words.clear(); for (int i = 0; i < 40; i++) st.words.push_back(pipWord()); CHECK(st.words[3] == "time,"); Serial.println("story: " + storyText()); st.words.clear();
  const char *j = "{\"a\":[{\"n\":\"x\\\"y\"},{\"n\":\"caf\\u00e9\",\"v\":-61.5}],\"b\":true,\"c\":null,\"d\":{\"e\":[]}}"; const char *p = jfirst(jget(j, "a"));
  CHECK(jstr(jget(p, "n")) == "x\"y"); p = jnext(p); CHECK(plain(jstr(jget(p, "n"))) == "cafe"); CHECK(jnum(jget(p, "v")) == -61.5); CHECK(jnext(p) == nullptr); CHECK(jtrue(jget(j, "b"))); CHECK(jstr(jget(j, "c")) == ""); CHECK(jfirst(jget(jget(j, "d"), "e")) == nullptr); CHECK(jget(j, "zz") == nullptr);
  CHECK(isoTime("2026-12-25T21:00:00Z") == isoTime("2026-12-25T14:00:00-07:00")); CHECK(isoTime("2026-12-25T14:00:00") == isoTime("2026-12-25T21:00:00.123Z"));
  CHECK(q20Name("giraffe") == "a giraffe"); CHECK(q20Name("owl") == "an owl"); CHECK(q20Name("the moon") == "the moon"); CHECK(wrap("one two three", 7).size() == 2); CHECK(wrap("abcdefghij", 4).size() == 3);
  q.asked.clear(); q20Builtin(); CHECK(q.items.size() > 100); { int won = 0; for (int g = 0; g < 12; g++) { int target = rnd(q.items.size()); q20Begin(); while (q.phase == 1 && q.used < 20) { q.used++; if (q.guess >= 0) { if (q.guess == target) { won++; break; } q.rejected.push_back(q.items[q.guess].name); } else q.asked.push_back({q.qi, q.items[target].a[q.qi]}); q20Next(); } } Serial.printf("q20 guessed %d of 12\n", won); CHECK(won >= 9); }
  for (int g = 0; g < 1; g++) { std::vector<int> seen(7); for (int i = 0; i < 6000; i++) seen[rollDie(6)]++; for (int i = 1; i < 7; i++) CHECK(seen[i] > 850 && seen[i] < 1150); }
  { Blip b; b.reset(); for (int k = 0; k < 3; k++) for (int i = 0; i < 36; i++) b.add(-70 + 6 * cosf((i * 5 - 90 - 40) * PI / 180) + ((int)rnd(3) - 1), i * 5 - 90); CHECK(b.solve()); CHECK(fabsf(b.dir - 40) < 15); Serial.printf("radar: 40 to the right found as %.0f\n", b.dir); }
  { Blip b; b.reset(); for (int i = 0; i < 36; i++) b.add(-70 + 6 * cosf((i * 5 - 90 - 180) * PI / 180), i * 5 - 90); CHECK(b.solve()); CHECK(fabsf(b.dir) > 150); }
  { Blip b; int wrong = 0; for (int t = 0; t < 60; t++) { b.reset(); for (int i = 0; i < 36; i++) b.add(-70 + ((int)rnd(9) - 4), i * 5 - 90); wrong += b.solve(); } Serial.printf("radar: noise called a direction %d of 60\n", wrong); CHECK(wrong <= 6); }
  { Blip b; b.reset(); for (int i = 0; i < 10; i++) b.add(-60, i * 5); CHECK(!b.solve()); } CHECK(metres(-59, true) < 1.6f); CHECK(metres(-85, true) > 5);
  localSayUntil = localMoodUntil = 0; q.phase = 0; pm.lines.clear(); Serial.printf("TESTS %d run, %d failed\n", n, bad);
}
void screenshot() {
  uint16_t *f = gfx->getFramebuffer(); int n = 410 * 502; std::vector<uint8_t> o; Serial.setTxTimeoutMs(2000);
  for (int i = 0; i < n;) { int k = 1; while (i + k < n && k < 255 && f[i + k] == f[i]) k++; o.push_back(k); o.push_back(f[i] >> 8); o.push_back(f[i] & 255); i += k; }
  Serial.printf("IMG %u\n", (unsigned)o.size()); for (size_t i = 0; i < o.size(); i += 512) Serial.write(o.data() + i, min((size_t)512, o.size() - i)); Serial.println(); Serial.flush(); Serial.setTxTimeoutMs(5);
}
void selfTest() {
  static String line;
  while (Serial.available()) {
    char ch = Serial.read(); if (ch != '\n') { line += ch; continue; }
    String l = line; line = ""; lastTouch = millis();
    if (l[0] == 'T') { int x, y; if (sscanf(l.c_str() + 1, "%d %d", &x, &y) == 2) { TapAt t = {(int16_t)x, (int16_t)y}; xQueueSend(tapQ, &t, 0); } }
    if (l[0] == 'S') screenshot();
    if (l[0] == 'B') { if (pages.empty()) go(gadgetsPage); else back(); }
    if (l[0] == 'H') goHome();
    if (l[0] == 'D') dragBy -= l.substring(1).toInt();
    if (l[0] == 'K') { kb.value = l.substring(2); dirty = true; }
    if (l[0] == 'L') { cfg.pcIp = "10.0.0.1"; cfg.pcKey = "000000"; linkOkAt = millis(); nextState = 0; }
    if (l[0] == 'U') { cfg.pcIp = cfg.pcKey = ""; linkOkAt = 0; }
    if (l[0] == 'N') unitTests();
    if (l[0] == 'G') growl(true);
    if (l[0] == 'M') { motionOn = true; delay(2500); Serial.printf("MOTION found %d, ready %d, drifted %.1f degrees\n", (int)motionOk, (int)motionReady, (float)facing); }
    if (l[0] == 'R') {   // made-up gadgets, as if you had just turned from side to side: 30 left, 45 right, behind, unknown
      openRadar(); rd.front = facing; const int D[4] = {-30, 45, 180, 0}; const DetectionType ty[4] = {DetectionType::AIRTAG, DetectionType::CAMERA, DetectionType::DRONE, DetectionType::FLOCK};
      rd.sweeping = true; for (int k = 0; k < 4; k++) { uint8_t mac[6] = {1, 2, 3, 4, 5, (uint8_t)k}; for (int i = 0; i < 36; i++) { fakeTurn = i * 5 - 90; radarHit(mac, ty[k], (int8_t)(-58 - k * 8 + (k == 3 ? 0 : 6 * cosf((i * 5 - 90 - D[k]) * PI / 180)))); } }
      fakeTurn = 0; for (auto &d : rd.dwell) d = 5000; }
    if (l[0] == 'A') { int a = l.indexOf(' '), b = l.indexOf(' ', a + 1), c = l.indexOf(' ', b + 1), id = l.substring(a + 1, b).toInt(); for (size_t i = 0; i < waiting.size(); i++) if (waiting[i]->code == id) { Ask *k = waiting[i]; waiting.erase(waiting.begin() + i); k->code = l.substring(b + 1, c).toInt(); k->res = l.substring(c + 1); xQueueSend(replyQ, &k, 0); break; } }
  }
}
