// Pip's games, with the same rules as the desktop: Q20, Hangman, one-word story, poems, dice, letters, magic, Yacht and 10,000.
#pragma once
#include "words.h"
#define COUNT(a) ((int)(sizeof(a) / sizeof(a[0])))
template <class T, int N> T pick(T const (&a)[N]) { return a[rnd(N)]; }
String lower(String s) { s.toLowerCase(); return s; }
String upper(String s) { s.toUpperCase(); return s; }
String cap(String s) { if (s.length()) s[0] = toupper(s[0]); return s; }
bool isVowel(char c) { return strchr("aeiouy", c) && c; }
Lines splitNames(const String &s, int most) {
  Lines out; int i = 0, n = s.length();
  while (i <= n && (int)out.size() < most) { int j = s.indexOf(',', i); if (j < 0) j = n; String t = s.substring(i, j); t.trim(); if (t.length()) out.push_back(t.substring(0, 14)); i = j + 1; }
  return out;
}

// ---------- choosing players (up to 6; Pip can take a seat) ----------
struct Player { String name; bool pip; };
void playersPage(const String &title, const String &note, const String &go_, std::function<void(std::vector<Player>)> start) {
  heading(title); para(note);
  if (card("Players: " + cfg.players, "Tap to change. Commas between names, up to 6.")) ask("Players, with commas", cfg.players, 90, [](String v) { if (splitNames(v, 6).size()) { cfg.players = v; prefs.putString("players", v); } });
  if (toggle("Pip plays too", cfg.pipPlays, "He takes one of the 6 seats")) { cfg.pipPlays = !cfg.pipPlays; prefs.putBool("pipplays", cfg.pipPlays); }
  if (btn(go_, 1)) {
    std::vector<Player> p; for (auto &n : splitNames(cfg.players, cfg.pipPlays ? 5 : 6)) p.push_back({n, false});
    if (cfg.pipPlays) p.push_back({"Pip", true});
    if (p.size()) start(p);
  }
}

// ---------- drawing dice ----------
void drawDie(int x, int y, int s, int sides, const String &v, bool held = false) {
  if (!visible(y - 4, s + 8)) return;
  struct Look { int sides; uint32_t col; int n; uint8_t p[6][2]; };
  static const Look L[] = {{4, 0xf3b9b0, 3, {{50,5},{97,92},{3,92}}}, {6, 0xbfe6cf, 4, {{8,8},{92,8},{92,92},{8,92}}}, {8, 0xb9d3f3, 4, {{50,3},{97,50},{50,97},{3,50}}},
    {10, 0xd6c2f0, 4, {{50,3},{96,42},{50,97},{4,42}}}, {12, 0xf6cf9f, 5, {{50,4},{95,37},{78,93},{22,93},{5,37}}}, {20, 0xf3e19a, 6, {{50,3},{93,27},{93,73},{50,97},{7,73},{7,27}}},
    {100, 0xa9e0dc, 4, {{50,3},{96,42},{50,97},{4,42}}}};
  const Look *l = &L[1]; for (auto &k : L) if (k.sides == sides) l = &k;
  auto X = [&](int i) { return x + l->p[i % l->n][0] * s / 100; }; auto Y = [&](int i) { return y + l->p[i % l->n][1] * s / 100; };
  if (held) gfx->fillRoundRect(x - 4, y - 4, s + 8, s + 8, 8, C(GOLD));
  for (int i = 1; i + 1 < l->n; i++) gfx->fillTriangle(X(0), Y(0), X(i), Y(i), X(i + 1), Y(i + 1), C(l->col));
  for (int i = 0; i < l->n; i++) { gfx->drawLine(X(i), Y(i), X(i + 1), Y(i + 1), C(0x2b5d46)); gfx->drawLine(X(i) + 1, Y(i), X(i + 1) + 1, Y(i + 1), C(0x2b5d46)); }
  int n = v.toInt();
  if (sides == 6 && n >= 1 && n <= 6 && v.length() == 1) {
    static const uint8_t D[6][6][2] = {{{50,50}}, {{28,28},{72,72}}, {{28,28},{50,50},{72,72}}, {{28,28},{72,28},{28,72},{72,72}}, {{28,28},{72,28},{50,50},{28,72},{72,72}}, {{28,25},{72,25},{28,50},{72,50},{28,75},{72,75}}};
    for (int i = 0; i < n; i++) gfx->fillCircle(x + D[n - 1][i][0] * s / 100, y + D[n - 1][i][1] * s / 100, max(2, s * 9 / 100), C(0x1f3a2e));
    return;
  }
  int size = s >= 70 ? (v.length() > 2 ? 2 : 3) : s >= 44 ? 2 : 1; if (textW(v, size) > s * 7 / 10) size = max(1, size - 1);
  textC(v, x + s / 2, y + (sides == 4 ? s * 62 / 100 : s / 2) - 4 * size, size, 0x1f3a2e);
}

// ---------- dice tray ----------
struct { std::vector<int> tray, got; int mod = 0, total = 0; String label; Lines hist; String l1 = "?", l2 = "?"; } dr;
String modText(int m) { return m ? String(m > 0 ? " + " : " - ") + abs(m) : ""; }
String trayLabel() {
  String o; for (int s : {4, 6, 8, 10, 12, 20, 100}) { int n = 0; for (int t : dr.tray) n += t == s; if (n) o += (o.length() ? " + " : "") + String(n) + "d" + s; }
  return o + modText(dr.mod);
}
std::vector<int> dr_rolled;                      // the dice the last roll used
void dicePage() {
  heading("Dice"); para("Tap dice to add them (up to 6). Tap one in the tray to take it out.");
  static const int T[] = {4, 6, 8, 10, 12, 20, 100};
  for (int i = 0; i < 7; i++) {
    int x = 18 + (i % 4) * 95, y = cy + (i / 4) * 92;
    drawDie(x + 12, y, 60, T[i], T[i] == 100 ? "%" : String(T[i])); textC("d" + String(T[i]), x + 42, y + 65, 2, MUTED);
    if (tapped(x, y, 90, 86) && dr.tray.size() < 6) { dr.tray.push_back(T[i]); std::sort(dr.tray.begin(), dr.tray.end()); }
  }
  cy += 186;
  if (dr.tray.empty()) para("The tray is empty.");
  else { for (size_t i = 0; i < dr.tray.size(); i++) { drawDie(18 + i * 63, cy, 54, dr.tray[i], "d" + String(dr.tray[i])); if (tapped(18 + i * 63, cy, 60, 60)) { dr.tray.erase(dr.tray.begin() + i); break; } } cy += 68; }
  int b = btnRow({"-1", dr.mod >= 0 ? "+" + String(dr.mod) : String(dr.mod), "+1", "Clear"}, -1, 2);
  if (b == 0) dr.mod = max(-20, dr.mod - 1); if (b == 2) dr.mod = min(20, dr.mod + 1);
  if (b == 3) { dr.tray.clear(); dr.mod = 0; dr.got.clear(); }
  if (btn("Roll " + trayLabel(), 1, dr.tray.size())) {
    dr_rolled = dr.tray; dr.got.clear(); dr.total = dr.mod; for (int s : dr.tray) { dr.got.push_back(rollDie(s)); dr.total += dr.got.back(); }
    dr.label = trayLabel(); dr.hist.insert(dr.hist.begin(), dr.label + " = " + dr.total); if (dr.hist.size() > 6) dr.hist.pop_back();
    bool nat20 = false, nat1 = false; for (size_t i = 0; i < dr.got.size(); i++) if (dr_rolled[i] == 20) { nat20 |= dr.got[i] == 20; nat1 |= dr.got[i] == 1; }
    if (nat20) react(BIG, "Natural 20! Critical hit!", 5); else if (nat1) react(RAIN, "Oof... a natural 1.", 4); else react(SUNNY, "You rolled " + String(dr.total) + "!");
  }
  if (dr.got.size()) {
    textC(String(dr.total), 205, cy, 5, GOLD); cy += 50;
    for (size_t i = 0; i < dr.got.size(); i++) drawDie(18 + (i % 3) * 127 + 20, cy + (i / 3) * 92, 82, dr_rolled[i], String(dr.got[i]));
    cy += 92 * ((dr.got.size() + 2) / 3) + 4; String line = dr.label + ": "; for (size_t i = 0; i < dr.got.size(); i++) line += (i ? " + " : "") + String(dr.got[i]); para(line);
  }
  for (size_t i = 1; i < dr.hist.size(); i++) para("Earlier: " + dr.hist[i]);
}
void lettersPage() {
  heading("Letter dice"); para("Two 12-sided dice with a letter on every side: ABCDEFGHIJKL and MNOPRSTUVWYZ (no Q or X).");
  drawDie(60, cy, 130, 12, dr.l1); drawDie(220, cy, 130, 12, dr.l2); cy += 146;
  if (btn("Roll letters", 1)) { dr.l1 = String("ABCDEFGHIJKL"[rnd(12)]); dr.l2 = String("MNOPRSTUVWYZ"[rnd(12)]); react(SUNNY, "Your letters: " + dr.l1 + " and " + dr.l2 + "!", 4); }
}

// ---------- the magic answer die: 10 yes, 5 maybe, 5 no ----------
const char *const MAGIC[20] = {"It is certain.", "It is decidedly so.", "Without a doubt.", "Yes, definitely.", "You may rely on it.", "As I see it, yes.", "Most likely.", "Outlook good.", "Yes.", "Signs point to yes.",
  "Reply hazy, try again.", "Ask again later.", "Better not tell you now.", "Cannot predict now.", "Concentrate and ask again.", "Don't count on it.", "My reply is no.", "My sources say no.", "Outlook not so good.", "Very doubtful."};
struct { String q; int a = -1; bool shaking = false; } mg;
void magicPage() {
  heading("Magic answer die");
  if (card(mg.q.length() ? mg.q : "Ask a yes-or-no question", "Tap to type it (you can skip this)")) ask("Your yes-or-no question", mg.q, 120, [](String v) { mg.q = v; mg.a = -1; });
  int x = 205 + (mg.shaking ? (int)rnd(17) - 8 : 0), y = cy + 104; cy += 216;
  if (visible(y - 104, 208)) {
    gfx->fillCircle(x, y, 102, C(0x2a3866)); gfx->fillCircle(x, y, 72, C(0x0e1430)); gfx->fillTriangle(x, y + 64, x - 60, y - 36, x + 60, y - 36, C(0x3b56c9));
    if (mg.a >= 0 && !mg.shaking) { Lines l = wrap(upper(MAGIC[mg.a]), 11); int ty = y - 24 - (l.size() > 3 ? 8 : 0); for (auto &t : l) { textC(t, x, ty, l.size() > 2 ? 1 : 2, 0xeaf0ff); ty += l.size() > 2 ? 12 : 20; } }
    else textC("?", x, y - 22, 5, 0xeaf0ff);
  }
  if (mg.shaking) dirty = true;
  if (btn("Shake", 1, !mg.shaking)) {
    mg.shaking = true; mg.a = -1; react(CURIOUS, mg.q.length() ? "Hmm... \"" + mg.q + "\"" : "Shake shake shake...", 2);
    later(900, [] { mg.shaking = false; mg.a = rnd(20); react(mg.a < 10 ? SUNNY : mg.a < 15 ? CURIOUS : RAIN, MAGIC[mg.a], 6); });
  }
  if (card("All 20 sides")) go([] { heading("All 20 sides"); for (int i = 0; i < 20; i++) para(String(i + 1) + ". " + MAGIC[i] + (i < 10 ? " (yes)" : i < 15 ? " (maybe)" : " (no)")); });
}

// ---------- Hangman ----------
struct { String hint, word, guessed; int wrong = 0; bool over = false, won = false; } hm;
Lines hmList;                                    // "Hint: word" lines from the PC, if he's linked (your own words too)
void hmSet(const String &hint, const String &word) { hm.hint = hint; hm.word = upper(word); hm.guessed = ""; hm.wrong = 0; hm.over = hm.won = false; }
void hmNew() {
  if (hmList.size()) { String l = hmList[rnd(hmList.size())]; int c = l.indexOf(':'); String a = l.substring(0, c), b = l.substring(c + 1); a.trim(); b.trim(); hmSet(a, b); }
  else { int i = rnd(COUNT(HANGMAN)); hmSet(HANGMAN[i][0], HANGMAN[i][1]); }
  say("I've got a word! " + hm.hint + ".", 4); toTop();
}
void hmGuess(char L) {
  if (hm.over || hm.guessed.indexOf(L) >= 0) return;
  hm.guessed += L;
  if (hm.word.indexOf(L) >= 0) { static const char *const Y[] = {"Nice one!", "Yes!", "Good guess!"}; react(SUNNY, pick(Y), 2); }
  else { hm.wrong++; static const char *const N[] = {"Uh oh!", "Nope!", "Eek!"}; react(RAIN, pick(N), 2); }
  bool missing = false; for (char c : hm.word) if (isupper(c) && hm.guessed.indexOf(c) < 0) missing = true;
  if (!missing) { hm.over = hm.won = true; react(BIG, "You got it! " + hm.word + "!", 6); }
  else if (hm.wrong >= 6) { hm.over = true; say("Aww! It was " + hm.word + ".", 6); }
}
void hangmanPage() {
  heading("Hangman"); para("Hint: " + hm.hint);
  int gx = 40, gy = cy; uint16_t w = C(INK);     // the gallows, one part per wrong guess
  if (visible(gy, 110)) {
    gfx->fillRect(gx, gy + 100, 90, 4, w); gfx->fillRect(gx + 14, gy, 4, 102, w); gfx->fillRect(gx + 14, gy, 62, 4, w); gfx->fillRect(gx + 72, gy, 3, 14, w);
    int hx = gx + 73; uint16_t r = C(WARN);
    if (hm.wrong > 0) { gfx->drawCircle(hx, gy + 24, 10, r); gfx->drawCircle(hx, gy + 24, 9, r); }
    if (hm.wrong > 1) gfx->fillRect(hx - 1, gy + 34, 3, 32, r);
    auto limb = [&](int x1, int y1, int x2, int y2) { for (int k = 0; k < 3; k++) gfx->drawLine(x1 + k, y1, x2 + k, y2, r); };
    if (hm.wrong > 2) limb(hx - 1, gy + 42, hx - 16, gy + 56); if (hm.wrong > 3) limb(hx - 1, gy + 42, hx + 14, gy + 56);
    if (hm.wrong > 4) limb(hx - 1, gy + 65, hx - 14, gy + 88); if (hm.wrong > 5) limb(hx - 1, gy + 65, hx + 12, gy + 88);
  }
  int ty = gy + 16; for (auto &l : wrap(hm.over ? (hm.won ? "You got it!" : "Out of guesses!") : String(6 - hm.wrong) + " wrong guesses left", 18)) { text(l, 160, ty, 2, MUTED); ty += 20; }
  cy += 116;
  String shown; for (char c : hm.word) shown += (!isupper(c) || hm.guessed.indexOf(c) >= 0 || hm.over) ? c : '_';
  int size = 3; for (auto &l : wrap(shown, 15)) { int x = 205 - (int)l.length() * 12; for (char c : l) { text(String(c), x, cy, size, GOLD); x += 24; } cy += 32; }
  cy += 6;
  if (hm.over) { if (btn("New word", 1)) hmNew(); }
  else for (int i = 0; i < 26; i++) {
    char L = 'A' + i; bool used = hm.guessed.indexOf(L) >= 0;
    if (btnAt(14 + (i % 7) * 55, cy + (i / 7) * 50, 51, 45, String(L), used && hm.word.indexOf(L) >= 0 ? 2 : 0, !used || hm.word.indexOf(L) >= 0) && !used) hmGuess(L);
  }
  if (!hm.over) cy += 206;
  if (btn("A friend types a word")) ask("Secret word (no peeking!)", "", 24, [](String v) { bool ok = false; for (char c : v) ok |= isalpha(c) != 0; if (ok) ask("Give a hint", "", 24, [v](String h) { hmSet(h.length() ? h : "A friend's word", v); say("Ooh, a secret word!", 3); }); }, true);
}
void startHangman() {
  hmNew(); go(hangmanPage);
  if (hmList.empty()) api("/api/hangman", [](int code, const String &r) {   // your own words from the PC, for the next round
    if (code != 200) return; int i = 0, n = r.length();
    while (i < n) { int j = r.indexOf('\n', i); if (j < 0) j = n; String l = plain(r.substring(i, j)); int c = l.indexOf(':'); if (l.length() && l[0] != '#' && c > 0 && c < (int)l.length() - 1) hmList.push_back(l); i = j + 1; }
  });
}

// ---------- Q20 ----------
struct QItem { String name, a; };
struct { Lines qs; std::vector<QItem> items; std::vector<std::pair<int, char>> asked; Lines rejected; int used = 0, qi = -1, guess = -1; String lastGuess, text, taught, newQ; int phase = 0; } q;   // phase 0 loading 1 playing 2 won 3 stumped 4 taught
void q20Fit() { for (auto &it : q.items) { it.a.replace("|", ""); while (it.a.length() < q.qs.size()) it.a += '?'; } }
void q20Builtin() {
  q.qs.clear(); q.items.clear();
  File f; if (disk && FFat.exists("/q20.txt")) f = FFat.open("/q20.txt");
  if (f) { while (f.available()) { String l = f.readStringUntil('\n'); int t = l.indexOf('\t'); if (l[0] == 'Q') q.qs.push_back(l.substring(1)); else if (l[0] == 'I' && t > 0) q.items.push_back({l.substring(1, t), l.substring(t + 1)}); } f.close(); }
  if (q.qs.size() < 20 || q.items.size() < 20) { q.qs.clear(); q.items.clear(); for (auto s : Q20_QUESTIONS) q.qs.push_back(s); for (auto &i : Q20_ITEMS) q.items.push_back({i[0], i[1]}); }
  q20Fit();
}
void q20Save() {
  if (!disk) return; File f = FFat.open("/q20.txt", FILE_WRITE); if (!f) return;
  for (auto &s : q.qs) f.print("Q" + s + "\n"); for (auto &i : q.items) f.print("I" + i.name + "\t" + i.a + "\n"); f.close();
}
float q20Score(const QItem &it) { float s = 0; for (auto &x : q.asked) { if (x.second == '?') continue; char c = it.a[x.first]; if (c == '?') s += .3f; else if (c != x.second) s += 1; } return s; }
void q20Next() {
  toTop(); q.qi = q.guess = -1;
  auto lose = [] { q.phase = 3; mood(RAIN, 6); say("You stumped me! What was it?", 60); };
  if (q.used >= 20) return lose();
  std::vector<std::pair<float, int>> r;
  for (size_t i = 0; i < q.items.size(); i++) { bool no = false; for (auto &x : q.rejected) no |= x == q.items[i].name; if (!no) r.push_back({q20Score(q.items[i]), (int)i}); }
  if (r.empty()) return lose();
  float best = 1e9; for (auto &x : r) best = min(best, x.first);
  std::vector<int> alive, top; for (auto &x : r) { if (x.first <= best + 1.001f) alive.push_back(x.second); if (x.first <= best + .001f) top.push_back(x.second); }
  bool guess = q.used >= 19 || (top.size() == 1 && (alive.size() == 1 || q.used >= 12));
  if (!guess) {
    float bv = 0;
    for (int k = 0; k < (int)q.qs.size(); k++) {
      bool was = false; for (auto &x : q.asked) was |= x.first == k; if (was) continue;
      int ny = 0, nn = 0; for (int i : alive) { ny += q.items[i].a[k] == 'y'; nn += q.items[i].a[k] == 'n'; }
      if (!ny || !nn) continue; float v = min(ny, nn) * 2 + (ny + nn) * .1f; if (v > bv) { bv = v; q.qi = k; }
    }
    guess = q.qi < 0;
  }
  if (guess) { q.guess = top[rnd(top.size())]; q.text = "Is it " + q.items[q.guess].name + "?"; } else q.text = q.qs[q.qi];
  mood(guess ? BIG : CURIOUS, 60); say(q.text, 60);
}
String q20Name(String t) {                       // "giraffe" -> "a giraffe"; keeps "the moon", "ice cream" and names
  t.trim(); if (t.indexOf(' ') >= 0 || isupper(t[0])) return t;
  return (strchr("aeiou", t[0]) ? "an " : "a ") + t;
}
String q20Plain(String t) { t = lower(t); t.trim(); for (auto p : {"a ", "an ", "the "}) if (t.startsWith(p)) { t = t.substring(strlen(p)); break; } t.trim(); return t; }
void q20Learn(const String &name, const String &question) {
  String asked = jlist(q.asked, [](const std::pair<int, char> &x) { return "{\"qi\":" + String(x.first) + ",\"ans\":\"" + String(x.second) + "\"}"; });
  String body = "{\"name\":" + jq(name) + ",\"asked\":" + asked + (question.length() ? ",\"question\":" + jq(question) + ",\"lastGuess\":" + jq(q.lastGuess) : "") + "}";
  if (linked()) api("/api/q20/learn", nullptr, body);   // the PC remembers too
  int at = -1; for (size_t i = 0; i < q.items.size(); i++) if (q20Plain(q.items[i].name) == q20Plain(name)) at = i;
  if (at < 0) { String a; for (size_t i = 0; i < q.qs.size(); i++) a += '?'; q.items.push_back({q20Name(name), a}); at = q.items.size() - 1; }
  for (auto &x : q.asked) if (x.second != '?' && q.items[at].a[x.first] == '?') q.items[at].a.setCharAt(x.first, x.second);
  q.taught = q.items[at].name;
  if (question.length() && q.lastGuess.length() && q.lastGuess != q.taught) {
    q.qs.push_back(question.endsWith("?") ? question : question + "?");
    for (auto &it : q.items) it.a += it.name == q.taught ? 'y' : it.name == q.lastGuess ? 'n' : '?';
  }
  q20Save();
}
void q20Begin() { q.asked.clear(); q.rejected.clear(); q.used = 0; q.lastGuess = q.newQ = ""; q.phase = 1; say("Think of anything... got it?", 4); q20Next(); }
void q20Load() {
  q.phase = 0;
  if (!linked()) { q20Builtin(); q20Begin(); return; }
  api("/api/q20", [](int code, const String &r) {   // the PC's brain knows everything he's been taught
    q.qs.clear(); q.items.clear();
    if (code == 200) {
      for (const char *p = jfirst(jget(r.c_str(), "questions")); p; p = jnext(p)) q.qs.push_back(plain(jstr(jget(p, "text"))));
      for (const char *p = jfirst(jget(r.c_str(), "items")); p; p = jnext(p)) q.items.push_back({plain(jstr(jget(p, "name"))), jstr(jget(p, "a"))});
      q20Fit();
    }
    if (q.qs.size() < 5 || q.items.size() < 5) q20Builtin();
    q20Begin();
  });
}
void q20Page() {
  if (q.phase == 0) { heading("Q20"); para("Warming up my brain..."); return; }
  if (q.phase == 1) {
    heading("Question " + String(q.used + 1) + " of 20"); for (auto &l : wrap(q.text, 20)) { text(l, 18, cy, 3, GOLD); cy += 30; } cy += 12;
    int b = -1; if (btn("Yes", 1)) b = 0; if (btn("No")) b = 1; if (btn("Not sure", 0, q.guess < 0)) b = 2;
    if (b < 0) return;
    q.used++;
    if (q.guess >= 0) {
      if (b == 0) { q.phase = 2; String n = q.items[q.guess].name; react(BIG, "Yay! It's " + n + "!", 8); q20Learn(n, ""); return; }
      q.lastGuess = q.items[q.guess].name; q.rejected.push_back(q.lastGuess);
    } else q.asked.push_back({q.qi, "yn?"[b]});
    q20Next(); return;
  }
  if (q.phase == 2) { heading("I got it in " + String(q.used) + "!"); if (btn("Play again", 1)) q20Begin(); return; }
  if (q.phase == 3) {
    heading("You stumped Pip!");
    if (btn("Teach Pip what it was", 1)) ask("What were you thinking of?", "", 40, [](String name) {
      if (!name.length()) return;
      auto finish = [name](String nq) { q20Learn(name, nq); q.phase = 4; react(BIG, "Ooh, " + q.taught + "! I'll remember.", 6); };
      if (!q.lastGuess.length()) return finish("");
      ask("A question that's YES for it, NO for " + q.lastGuess + " (or just OK)", "", 80, finish);
    });
    if (btn("Play again")) q20Begin(); return;
  }
  heading("Thanks!"); para("Pip will know " + q.taught + " next time."); if (btn("Play again", 1)) q20Begin();
}

// ---------- one-word story ----------
struct { std::vector<Player> ps; Lines words; std::vector<std::pair<String, String>> turns; int turn = 0, game = 0; bool over = false; } st;
bool ends(const String &w, const char *set) { return w.length() && strchr(set, w[w.length() - 1]); }
const Words &wordsOf(const char *kind) { for (auto &w : STORY_WORDS) if (!strcmp(w.kind, kind)) return w; return STORY_WORDS[0]; }
const char *wordKind(const String &word) {
  String w; for (char c : word) if (isalpha(c)) w += (char)tolower(c);
  for (auto &k : STORY_WORDS) for (int i = 0; i < k.n; i++) if (w == k.w[i]) return k.kind;
  auto in = [&](std::initializer_list<const char *> l) { for (auto x : l) if (w == x) return true; return false; };
  if (in({"is","was","were","went","had","did","saw","made","got","said","ran","flew","fell","took","found"})) return "verb";
  if (in({"he","she","we","i","you"})) return "pronoun";
  if (in({"an","this","that","my","his","her","their","our","your"})) return "article";
  if (in({"in","on","at","to","from","of","for","by","near"})) return "prep";
  if (w.endsWith("ly")) return "adverb"; if (w.endsWith("ed")) return "verb";
  if (w.endsWith("y") || w.endsWith("ful") || w.endsWith("ous") || w.endsWith("ish") || w.endsWith("ive")) return "adj";
  return "noun";
}
String pipWord() {
  static const char *const OPEN[] = {"Once", "upon", "a", "time,"};
  size_t n = st.words.size(); if (n < 4) { bool same = true; for (size_t i = 0; i < n; i++) same &= st.words[i] == OPEN[i]; if (same) return OPEN[n]; }
  int len = 0; for (int i = (int)n - 1; i >= 0 && !ends(st.words[i], ".!?"); i--) len++;
  String last = n ? st.words[n - 1] : "."; const char *k = ends(last, ".!?") ? "start" : ends(last, ",") ? "clause" : wordKind(last), *next = "verb"; int r = rnd(100);
  auto is = [&](const char *x) { return !strcmp(k, x); };
  if (is("start")) next = r < 60 ? "article" : "pronoun"; else if (is("clause")) next = r < 75 ? "article" : "pronoun"; else if (is("article")) next = r < 50 ? "adj" : "noun";
  else if (is("adj")) next = r < 75 ? "noun" : "adj"; else if (is("noun")) next = r < 65 ? "verb" : r < 85 ? "conj" : "prep"; else if (is("pronoun")) next = r < 80 ? "verb" : "adverb";
  else if (is("verb")) next = r < 35 ? "prep" : r < 70 ? "article" : "adverb"; else if (is("prep")) next = "article"; else if (is("conj")) next = r < 50 ? "pronoun" : "article";
  const Words &wl = wordsOf(next); String w = wl.w[rnd(wl.n)]; if (is("start")) w = cap(w);
  if (len >= 7 && (!strcmp(next, "noun") || !strcmp(next, "adverb"))) w += rnd(3) < 2 ? "." : "!";
  return w;
}
String storyText() { String o; bool c = true; for (auto &w : st.words) { o += (o.length() ? " " : "") + (c ? cap(w) : w); c = ends(w, ".!?"); } return o; }
bool withPip(const std::vector<Player> &p) { for (auto &x : p) if (x.pip) return true; return false; }
String namesJson(const std::vector<Player> &p) { return jlist(p, [](const Player &x) { return jq(x.name); }); }
void storyTurn();
void addWord(const String &w) { st.words.push_back(w); st.turns.push_back({st.ps[st.turn].name, w}); st.turn = (st.turn + 1) % st.ps.size(); storyTurn(); }
void storyTurn() {
  if (!st.ps[st.turn].pip) return;
  int g = st.game; mood(CURIOUS, 2); later(1400, [g] { if (g != st.game || st.over) return; String w = pipWord(); say("My word: " + w, 4); addWord(w); });
}
void storyPage() {
  if (st.over) {
    heading("The end!"); para(st.words.size() ? storyText() : String("No story this time."), INK);
    if (st.words.size()) para(linked() && withPip(st.ps) ? "Saved on the watch and in Pip's stories folder on your PC." : "Saved on the watch.");
    if (btn("New story", 1)) back(); return;
  }
  Player &p = st.ps[st.turn]; heading(p.name + "'s turn"); para(st.words.size() ? storyText() : String("(nothing yet)"), INK);
  if (p.pip) para("Pip is thinking...");
  else if (btn("Add a word", 1)) ask(p.name + ": one word", "", 25, [](String w) {
    bool ok = w.length(); for (size_t i = 0; i < w.length(); i++) ok &= isalnum(w[i]) || w[i] == '\'' || w[i] == '-' || (i + 1 == w.length() && i && strchr(".,!?", w[i]));
    if (ok) addWord(w); else say(w.indexOf(' ') >= 0 ? "Just one word, please!" : "Letters only (you can end with . , ! or ?)", 4);
  });
  if (btn("The end")) {
    st.over = true; st.game++;
    if (st.words.size()) {
      if (!ends(st.words.back(), ".!?")) st.words.back() += ".";
      String who; for (auto &x : st.ps) who += (who.length() ? ", " : "") + x.name;
      saveStory("story", "One-word story\nPlayers: " + who + "\n\n" + storyText());
      if (withPip(st.ps)) api("/api/story", nullptr, "{\"players\":" + namesJson(st.ps) + ",\"turns\":" + jlist(st.turns, [](const std::pair<String, String> &t) { return "{\"who\":" + jq(t.first) + ",\"word\":" + jq(t.second) + "}"; }) + ",\"story\":" + jq(storyText()) + "}");
      react(BIG, "What a story! Bravo!", 5);
    } else say("No words yet!", 3);
  }
}
void storySetup() { playersPage("One-word story", "Take turns adding one word at a time.", "Start the story", [](std::vector<Player> p) { st.ps = p; st.words.clear(); st.turns.clear(); st.turn = 0; st.over = false; st.game++; go(storyPage); storyTurn(); }); }

// ---------- haiku and poems ----------
struct Form { const char *name; int n; uint8_t syl[5]; const char *rhyme, *note; };
const Form FORMS[] = {{"Haiku", 3, {5,7,5}, "", "3 lines: 5, 7 and 5 syllables"}, {"Tanka", 5, {5,7,5,7,7}, "", "5 lines: 5, 7, 5, 7 and 7 syllables"}, {"Cinquain", 5, {2,4,6,8,2}, "", "5 lines: 2, 4, 6, 8 and 2 syllables"},
  {"Limerick", 5, {8,8,5,5,8}, "AABBA", "5 bouncy lines that rhyme AABBA"}, {"Rhyming couplets", 0, {}, "pairs", "pairs of lines that rhyme (up to 12 lines)"}, {"Acrostic", 0, {}, "", "each line starts with the next letter of your word"}, {"Free verse", 0, {}, "", "any lines you like (up to 16)"}};
enum { F_COUPLETS = 4, F_ACROSTIC = 5, F_FREE = 6 };
struct { int form = 0, turn = 0, game = 0; String topic; std::vector<Player> ps; Lines lines, who; bool over = false; } pm;
int syllables(const String &t) {
  int total = 0; String w; String s = lower(t) + " ";
  for (char ch : s) {
    if (isalpha(ch)) { w += ch; continue; } if (ch != ' ' && ch != '-') continue; if (!w.length()) continue;
    if (w.length() <= 3) { total++; w = ""; continue; }
    int n = w.length(); auto odd = [&](int i) { return i >= 0 && !strchr("laeiouy", w[i]); };
    if (w.endsWith("es") && odd(n - 3)) w.remove(n - 3); else if (w.endsWith("ed")) w.remove(n - 2); else if (w.endsWith("e") && odd(n - 2)) w.remove(n - 2);
    if (w.startsWith("y")) w.remove(0, 1);
    int k = 0; for (size_t i = 0; i < w.length();) { if (isVowel(w[i])) { k++; i += i + 1 < w.length() && isVowel(w[i + 1]) ? 2 : 1; } else i++; }
    total += max(1, k); w = "";
  }
  return total;
}
String rhymeKey(const String &word) {
  String w; for (char c : word) if (isalpha(c)) w += (char)tolower(c); if (!w.length()) return "";
  for (auto &f : RHYMES) for (int i = 0; i < f.n; i++) if (w == f.w[i]) return f.kind;
  static const char *const E[][2] = {{"ight","night"},{"ite","night"},{"ead","bed"},{"ue","blue"},{"ew","blue"},{"oo","blue"},{"ea","tree"},{"ee","tree"},{"igh","sky"},{"ie","sky"}};
  for (auto &e : E) if (w.endsWith(e[0])) return e[1];
  int i = w.length() - 1; while (i >= 0 && !isVowel(w[i])) i--; if (i < 0) return w; while (i > 0 && isVowel(w[i - 1])) i--;
  w = w.substring(i); if (w.endsWith("e")) w.remove(w.length() - 1); return w;
}
String lastWord(const String &l) { int e = l.length(); while (e > 0 && !isalpha(l[e - 1])) e--; int s = e; while (s > 0 && (isalpha(l[s - 1]) || l[s - 1] == '\'' || l[s - 1] == '-')) s--; return l.substring(s, e); }
struct Rule { int target = 0, most = 0; String rhyme; char letter = 0; bool starts = false; };
Rule poemRule() {
  const Form &f = FORMS[pm.form]; int i = pm.lines.size(); Rule r; bool pairs = pm.form == F_COUPLETS; int rn = pairs ? 0 : strlen(f.rhyme);
  if (i < f.n) r.target = f.syl[i];
  if (pairs) { if (i % 2) r.rhyme = lastWord(pm.lines[i - 1]); else r.starts = true; }
  else if (i < rn) { int j = strchr(f.rhyme, f.rhyme[i]) - f.rhyme; if (j < i) r.rhyme = lastWord(pm.lines[j]); else r.starts = strchr(f.rhyme + i + 1, f.rhyme[i]) != nullptr; }
  if (pm.form == F_ACROSTIC && i < (int)pm.topic.length()) r.letter = pm.topic[i];
  r.most = pairs ? 12 : pm.form == F_FREE ? 16 : pm.form == F_ACROSTIC ? pm.topic.length() : f.n;
  return r;
}
String ruleText(const Rule &r) {
  String o; auto add = [&](const String &s) { o += (o.length() ? ", " : "") + s; };
  if (r.target) add(String(r.target) + " syllables"); if (r.rhyme.length()) add("rhyme with '" + r.rhyme + "'"); if (r.letter) add(String("start with ") + (char)toupper(r.letter));
  return o.length() ? o : String("anything you like");
}
String fillPoem(const char *t, const String &topic) {
  String o;
  for (; *t; t++) {
    if (*t != '{' || t[1] == 'E') { o += *t; continue; }
    const char *e = strchr(t, '}'); String k = String(t + 1).substring(0, e - t - 1);
    for (auto &w : POEM_WORDS) if (k == w.kind) o += k == "noun" && topic.length() && chance(50) ? topic : String(w.w[rnd(w.n)]);
    t = e;
  }
  return o;
}
String pipLine(const Rule &r) {
  String topic = pm.form == F_ACROSTIC ? "" : pm.topic, best; int bestScore = 999; Lines tails;
  if (r.rhyme.length()) { String key = rhymeKey(r.rhyme); for (auto &f : RHYMES) if (key == f.kind) for (int i = 0; i < f.n; i++) if (lower(r.rhyme) != f.w[i]) tails.push_back(f.w[i]); }
  else if (r.starts) { const Words &f = RHYMES[rnd(COUNT(RHYMES))]; for (int i = 0; i < f.n; i++) tails.push_back(f.w[i]); }
  for (int t = 0; t < 400 && bestScore; t++) {
    String l; if (r.rhyme.length() || r.starts) { l = fillPoem(pick(RHYME_LINES), topic); l.replace("{E}", tails.size() ? tails[rnd(tails.size())] : lower(r.rhyme)); } else l = fillPoem(pick(POEM_LINES), topic);
    if (r.letter) l = String(STARTERS[tolower(r.letter) - 'a']) + " " + l;
    int s = r.target ? abs(syllables(l) - r.target) : 0; if (s < bestScore) { best = l; bestScore = s; }
  }
  return cap(best);
}
String poemTitle() { return pm.form == F_ACROSTIC ? upper(pm.topic) : pm.topic.length() ? cap(pm.topic) : String(FORMS[pm.form].name); }
void poemEnd() {
  pm.over = true; pm.game++; if (pm.lines.empty()) { say("No lines yet!", 3); return; }
  String body = poemTitle() + "\n"; for (auto &l : pm.lines) body += "\n" + l;
  saveStory("poem", body);
  if (withPip(pm.ps)) api("/api/poem", nullptr, "{\"form\":" + jq(FORMS[pm.form].name) + ",\"players\":" + namesJson(pm.ps) + ",\"lines\":" + jlist(pm.lines, jq) + ",\"who\":" + jlist(pm.who, jq) + ",\"poem\":" + jq(body) + "}");
  react(BIG, "What a poem! Bravo, poets!", 5);
}
void poemTurn();
void addLine(const String &l) { pm.who.push_back(pm.ps[pm.turn].name); pm.lines.push_back(l); pm.turn = (pm.turn + 1) % pm.ps.size(); if ((int)pm.lines.size() >= poemRule().most) poemEnd(); else poemTurn(); }
void poemTurn() {
  if (!pm.ps[pm.turn].pip) return;
  int g = pm.game; mood(CURIOUS, 2); later(1600, [g] { if (g != pm.game || pm.over) return; String l = pipLine(poemRule()); say(l, 6); addLine(l); });
}
void poemPage() {
  if (!pm.over) { Player &p = pm.ps[pm.turn]; heading(p.pip ? String("Pip's line...") : p.name + "'s line"); para("This line: " + ruleText(poemRule())); } else heading("The end!");
  para(poemTitle(), GOLD); for (auto &l : pm.lines) para(l, INK);
  if (pm.over) { if (pm.lines.size()) para(linked() && withPip(pm.ps) ? "Saved on the watch and your PC." : "Saved on the watch."); if (btn("New poem", 1)) back(); return; }
  if (pm.ps[pm.turn].pip) para("Pip is thinking...");
  else if (btn("Write my line", 1)) {
    Rule r = poemRule();
    ask("Your line: " + ruleText(r), "", 80, [](String l) { if (l.length()) addLine(l); }, false, [r](const String &t) {
      if (!t.length()) return String(""); int n = syllables(t); String o = String(n) + " syllables" + (r.target ? n == r.target ? " OK" : " (needs " + String(r.target) + ")" : "");
      if (r.rhyme.length()) o += rhymeKey(lastWord(t)) == rhymeKey(r.rhyme) ? ", rhymes!" : ", no rhyme yet"; if (r.letter) o += tolower(t[0]) == tolower(r.letter) ? ", starts right" : String(", start with ") + (char)toupper(r.letter);
      return o;
    });
  }
  if (btn("The end")) poemEnd();
}
void poemSetup() {
  heading("Haiku & poems"); for (int i = 0; i < COUNT(FORMS); i++) if (card(FORMS[i].name, FORMS[i].note, pm.form == i)) pm.form = i;
  bool ac = pm.form == F_ACROSTIC;
  if (card(String(ac ? "Your word: " : "Topic: ") + (pm.topic.length() ? pm.topic : String(ac ? "(2-12 letters)" : "(optional)")), "Tap to type")) ask(ac ? "Your word" : "Topic", pm.topic, 20, [](String v) { String o; for (char c : v) if (isalpha(c) || c == ' ' || c == '-') o += c; pm.topic = o; });
  playersPage("Poets", "Take turns writing lines.", "Start the poem", [ac](std::vector<Player> p) {
    bool ok = pm.topic.length() >= 2 && pm.topic.length() <= 12; for (char c : pm.topic) ok &= isalpha(c) != 0;
    if (ac && !ok) { say("Type a word of 2-12 letters for the acrostic.", 4); return; }
    pm.ps = p; pm.lines.clear(); pm.who.clear(); pm.turn = 0; pm.over = false; pm.game++; say("Let's write a " + lower(FORMS[pm.form].name) + "!", 3); go(poemPage); poemTurn();
  });
}

// ---------- Yacht: 5 dice, 3 rolls a turn, 13 boxes ----------
const char *const YCATS[13] = {"Ones", "Twos", "Threes", "Fours", "Fives", "Sixes", "3 of a kind", "4 of a kind", "Full house", "Small straight", "Large straight", "Yacht", "Chance"};
struct YPlayer { Player p; int card[13]; int bonus; };
struct { std::vector<YPlayer> ps; int turn = 0, dice[5] = {1,2,3,4,5}, rolls = 0, game = 0; bool held[5] = {}, busy = false, over = false; } ya;
void counts(const int *d, int n, int *c) { for (int i = 0; i < 7; i++) c[i] = 0; for (int i = 0; i < n; i++) c[d[i]]++; }
int yMax(const int *d) { int c[7]; counts(d, 5, c); return *std::max_element(c, c + 7); }
int yScore(int k, const int *d, bool joker) {
  int c[7]; counts(d, 5, c); int sum = 0; for (int i = 0; i < 5; i++) sum += d[i]; int mx = yMax(d);
  auto run = [&](int a, int b) { for (int i = a; i <= b; i++) if (!c[i]) return false; return true; };
  if (k < 6) return c[k + 1] * (k + 1);
  bool three = false, two = false; for (int i = 1; i < 7; i++) { three |= c[i] == 3; two |= c[i] == 2; }
  switch (k) { case 6: return mx >= 3 ? sum : 0; case 7: return mx >= 4 ? sum : 0; case 8: return joker || (three && two) ? 25 : 0;
    case 9: return joker || run(1, 4) || run(2, 5) || run(3, 6) ? 30 : 0; case 10: return joker || run(1, 5) || run(2, 6) ? 40 : 0; case 11: return mx == 5 ? 50 : 0; default: return sum; }
}
bool yJoker(const YPlayer &p) { return yMax(ya.dice) == 5 && p.card[11] >= 0; }
int yUpper(const YPlayer &p) { int s = 0; for (int i = 0; i < 6; i++) s += max(0, p.card[i]); return s; }
int yTotal(const YPlayer &p) { int s = p.bonus + (yUpper(p) >= 63 ? 35 : 0); for (int v : p.card) s += max(0, v); return s; }
int yFilled(const YPlayer &p) { int n = 0; for (int v : p.card) n += v >= 0; return n; }
void yTurn();
void yRoll() { if (ya.rolls >= 3) return; for (int i = 0; i < 5; i++) if (!ya.held[i]) ya.dice[i] = rollDie(6); ya.rolls++; if (yMax(ya.dice) == 5) react(BIG, "YACHT! Five of a kind!", 4); dirty = true; }
void yPick(int k) {
  YPlayer &p = ya.ps[ya.turn]; if (ya.over || !ya.rolls || p.card[k] >= 0) return;
  bool j = yJoker(p); if (j && p.card[11] == 50) { p.bonus += 100; react(BIG, "Yacht bonus! +100", 3); }
  p.card[k] = yScore(k, ya.dice, j); toTop();
  bool done = true; for (auto &x : ya.ps) done &= yFilled(x) == 13;
  if (done) { ya.over = true; auto *w = &ya.ps[0]; for (auto &x : ya.ps) if (yTotal(x) > yTotal(*w)) w = &x; react(BIG, w->p.pip ? String("I win! What a game!") : "Yay, " + w->p.name + " wins with " + yTotal(*w) + "!", 6); return; }
  ya.turn = (ya.turn + 1) % ya.ps.size(); yTurn();
}
bool pipHolds(const YPlayer &p) {                // which dice Pip keeps; true if he keeps them all
  int c[7]; counts(ya.dice, 5, c); bool three = false, two = false; for (int i = 1; i < 7; i++) { three |= c[i] == 3; two |= c[i] == 2; }
  if (p.card[8] < 0 && three && two) { for (bool &h : ya.held) h = true; return true; }
  if (p.card[10] < 0 || p.card[9] < 0) for (int a = 1; a <= 2; a++) {
    int n = 0; for (int v = a; v < a + 5; v++) n += c[v] > 0; if (n < 4) continue;
    bool used[7] = {}; bool all = true; for (int i = 0; i < 5; i++) { int v = ya.dice[i]; ya.held[i] = v >= a && v < a + 5 && !used[v]; used[v] = true; all &= ya.held[i]; } return all;
  }
  int best = 6; for (int f = 1; f <= 6; f++) if (c[f] * 10 + f > c[best] * 10 + best) best = f;
  bool all = true; for (int i = 0; i < 5; i++) { ya.held[i] = ya.dice[i] == best; all &= ya.held[i]; } return all;
}
void pipYacht(int g, int step) {                 // one step at a time, so you can watch him play
  if (g != ya.game || ya.over) return;
  YPlayer &p = ya.ps[ya.turn];
  if (step < 3) {
    yRoll(); bool stop = step == 2; if (!stop) { bool keep[5]; memcpy(keep, ya.held, 5); stop = pipHolds(p); bool h[5]; memcpy(h, ya.held, 5); memcpy(ya.held, keep, 5); if (!stop) later(900, [g, h] { if (g == ya.game) { memcpy(ya.held, h, 5); } }); }
    later(stop ? 1300 : 1900, [g, step, stop] { pipYacht(g, stop ? 3 : step + 1); }); return;
  }
  static const int PAR[13] = {2, 5, 8, 11, 14, 17, 15, 8, 15, 18, 12, 10, 22}; bool j = yJoker(p); int best = -1, bv = -10000;
  for (int k = 0; k < 13; k++) if (p.card[k] < 0) { int v = yScore(k, ya.dice, j) - PAR[k]; if (v > bv) { bv = v; best = k; } }
  ya.busy = false; say("I'll put " + String(yScore(best, ya.dice, j)) + " in " + lower(YCATS[best]) + ".", 3); yPick(best);
}
void yTurn() {
  ya.rolls = 0; for (bool &h : ya.held) h = false;
  if (ya.ps[ya.turn].p.pip) { ya.busy = true; mood(CURIOUS, 3); say("My turn! Here goes...", 3); int g = ya.game; later(1000, [g] { pipYacht(g, 0); }); }
}
void yStart(const std::vector<Player> &p) { ya.ps.clear(); for (auto &x : p) { YPlayer y; y.p = x; y.bonus = 0; for (int &v : y.card) v = -1; ya.ps.push_back(y); } ya.turn = 0; ya.over = ya.busy = false; ya.game++; yTurn(); toTop(); }
void yachtPage() {
  YPlayer &p = ya.ps[ya.turn]; int least = 13; for (auto &x : ya.ps) least = min(least, yFilled(x)); bool can = !ya.over && !ya.busy && ya.rolls > 0;
  if (ya.over) {
    int best = 0; for (auto &x : ya.ps) best = max(best, yTotal(x)); String w; int n = 0; for (auto &x : ya.ps) if (yTotal(x) == best) { w += (n++ ? " and " : "") + x.p.name; }
    heading("Yacht: game over"); para(w + (n > 1 ? " tie with " : " wins with ") + best + " points!", GOLD);
    if (btn("Play again", 1)) { std::vector<Player> v; for (auto &x : ya.ps) v.push_back(x.p); yStart(v); return; }
  } else {
    heading(p.p.name + ", round " + min(13, least + 1));
    if (ya.rolls) {
      for (int i = 0; i < 5; i++) { drawDie(20 + i * 76, cy + 4, 64, 6, String(ya.dice[i]), ya.held[i]); if (tapped(16 + i * 76, cy, 74, 74) && !ya.busy && ya.rolls < 3) ya.held[i] = !ya.held[i]; } cy += 80;
      para(ya.busy ? "Pip is rolling..." : ya.rolls < 3 ? "Tap dice to keep them, or pick a box." : "Pick a box to score.");
    }
    if (btn(ya.rolls ? "Roll again (" + String(3 - ya.rolls) + " left)" : String("Roll"), 1, !ya.busy && ya.rolls < 3)) yRoll();
  }
  bool j = can && yJoker(p);
  for (int k = 0; k < 13; k++) {
    if (k == 6) { para("Bonus at 63: " + (yUpper(p) >= 63 ? String("35!") : String(yUpper(p)) + "/63")); }
    text(YCATS[k], 22, cy + 13, 2, p.card[k] >= 0 ? MUTED : INK);
    if (p.card[k] >= 0) text(String(p.card[k]), 330, cy + 13, 2, INK); else if (can && btnAt(290, cy, 106, 40, String(yScore(k, ya.dice, j)), 2)) { yPick(k); return; }
    cy += 44;
  }
  if (p.bonus) para("Yacht bonus: " + String(p.bonus));
  para("Totals", GOLD); for (auto &x : ya.ps) para(x.p.name + ": " + yTotal(x), INK);
  if (card("How to score")) go([] { heading("Yacht scoring"); para("Ones to Sixes: add up only that number. 63 or more in those six gives a 35 bonus."); para("3 or 4 of a kind: add up all five dice. Full house: 25. Small straight (4 in a row): 30. Large straight: 40. Yacht (5 the same): 50. Chance: add up all five."); para("Each extra Yacht after scoring 50 gives 100 more, and can fill a full house or straight box. If nothing fits, you must put a 0 somewhere."); });
}
void yachtSetup() { playersPage("Yacht", "Roll 5 dice up to 3 times a turn, then fill one of 13 boxes. Most points wins.", "Start", [](std::vector<Player> p) { go(yachtPage); yStart(p); }); }

// ---------- 10,000 ----------
struct TPlayer { Player p; int score; bool on; int turns; };
struct { std::vector<TPlayer> ps; std::vector<int> dice; std::vector<bool> pick; int turn = 0, last = -1, pts = 0, left = 6, phase = 0, game = 0; bool over = false, busy = false; String msg; } tt;   // phase 0 start 1 pick 2 bust
int tScore(const std::vector<int> &v) {          // points if every one of these dice scores, else 0
  if (v.empty()) return 0; int c[7]; counts(v.data(), v.size(), c);
  if (v.size() == 6) { int ones = 0, twos = 0; for (int i = 1; i < 7; i++) { ones += c[i] == 1; twos += c[i] == 2; } if (ones == 6) return 1500; if (twos == 3) return 1000; }
  int s = 0; for (int f = 1; f <= 6; f++) { int n = c[f]; if (n >= 3) { s += (f == 1 ? 1000 : f * 100) << (n - 3); n = 0; } if (f == 1) s += n * 100; else if (f == 5) s += n * 50; else if (n) return 0; }
  return s;
}
int tBest(const std::vector<int> &d, int *mask = nullptr) { int best = 0; for (int m = 1; m < (1 << d.size()); m++) { std::vector<int> v; for (size_t i = 0; i < d.size(); i++) if (m >> i & 1) v.push_back(d[i]); int s = tScore(v); if (s > best) { best = s; if (mask) *mask = m; } } return best; }
int tSel() { std::vector<int> v; for (size_t i = 0; i < tt.dice.size(); i++) if (tt.pick[i]) v.push_back(tt.dice[i]); return tScore(v); }
int tPicked() { int n = 0; for (bool b : tt.pick) n += b; return n; }
void tTurn();
void tRoll() {
  if (tt.phase == 1) { int s = tSel(); if (!s) return; tt.pts += s; tt.left -= tPicked(); tt.msg = ""; if (!tt.left) { tt.left = 6; tt.msg = "Hot dice! You get all six back."; react(BIG, "Hot dice!", 3); } }
  tt.dice.clear(); for (int i = 0; i < tt.left; i++) tt.dice.push_back(rollDie(6)); tt.pick.assign(tt.left, false);
  if (!tBest(tt.dice)) { tt.phase = 2; tt.msg = "Nothing scores!" + (tt.pts ? " The " + String(tt.pts) + " points from this turn are lost." : String("")); tt.pts = 0; react(RAIN, "Oh no, nothing scores!", 3); } else tt.phase = 1;
  dirty = true;
}
void tNext() {
  if (tt.phase == 2) tt.ps[tt.turn].turns++;
  tt.turn = (tt.turn + 1) % tt.ps.size();
  if (tt.last >= 0 && tt.turn == tt.last) { tt.over = true; auto *w = &tt.ps[0]; for (auto &x : tt.ps) if (x.score > w->score) w = &x; react(BIG, w->p.pip ? String("I win! Hooray!") : "Yay, " + w->p.name + " wins with " + w->score + "!", 6); return; }
  tTurn();
}
void tBank() {
  TPlayer &p = tt.ps[tt.turn]; int s = tSel(), total = tt.pts + s; if (!s || (!p.on && total < 500)) return;
  p.score += total; p.on = true; p.turns++; say(p.p.name + " banks " + total + "!", 3);
  if (p.score >= 10000 && tt.last < 0) { tt.last = tt.turn; if (tt.ps.size() > 1) react(BIG, p.p.name + " hit 10,000! One last turn for everyone else.", 5); }
  tNext();
}
void pipTen(int g, int step) {                   // step 0 roll, 1 pick dice, 2 decide, 3 bust
  if (g != tt.game || tt.over) return;
  if (step == 0) { tRoll(); int n = tt.phase == 2 ? 3 : 1; later(n == 3 ? 1600 : 1000, [g, n] { pipTen(g, n); }); return; }
  if (step == 3) { tt.busy = false; tNext(); return; }
  int mask = 0, s = tBest(tt.dice, &mask);
  if (step == 1) { for (size_t i = 0; i < tt.dice.size(); i++) tt.pick[i] = mask >> i & 1; later(1100, [g] { pipTen(g, 2); }); return; }
  TPlayer &p = tt.ps[tt.turn]; int pts = tt.pts + s, left = tt.left - tPicked(), lead = 0; if (!left) left = 6; for (auto &x : tt.ps) if (&x != &p) lead = max(lead, x.score);
  bool bank = !p.on && pts < 500 ? false : tt.last >= 0 ? p.score + pts > lead : p.score + pts >= 10000 ? true : left != 6 && (pts >= 1000 || (left <= 2 && pts >= 300) || (left == 3 && pts >= 500));
  if (bank) { tt.busy = false; tBank(); } else pipTen(g, 0);
}
void tTurn() { tt.dice.clear(); tt.pick.clear(); tt.pts = 0; tt.left = 6; tt.phase = 0; tt.msg = ""; toTop(); if (tt.ps[tt.turn].p.pip) { tt.busy = true; mood(CURIOUS, 3); say("My turn!", 2); int g = tt.game; later(1000, [g] { pipTen(g, 0); }); } }
void tStart(const std::vector<Player> &p) { tt.ps.clear(); for (auto &x : p) tt.ps.push_back({x, 0, false, 0}); tt.turn = 0; tt.last = -1; tt.over = tt.busy = false; tt.game++; tTurn(); }
void tenPage() {
  TPlayer &p = tt.ps[tt.turn];
  if (tt.over) {
    int best = 0; for (auto &x : tt.ps) best = max(best, x.score); String w; int n = 0; for (auto &x : tt.ps) if (x.score == best) w += (n++ ? " and " : "") + x.p.name;
    heading("10,000: game over"); para(w + (n > 1 ? " tie with " : " wins with ") + best + "!", GOLD); if (tt.ps.size() == 1) para("It took " + String(p.turns) + " turns.");
    if (btn("Play again", 1)) { std::vector<Player> v; for (auto &x : tt.ps) v.push_back(x.p); tStart(v); return; }
  } else {
    int s = tSel(), k = tPicked(); heading(p.p.name + "'s turn" + (tt.last >= 0 ? " (last)" : ""));
    para("This turn: " + String(tt.pts) + (k ? s ? " + " + String(s) + " picked" : String(" (those dice don't all score)") : String("")), k && !s ? WARN : GOLD);
    for (size_t i = 0; i < tt.dice.size(); i++) { int x = 20 + (i % 3) * 126 + 14, y = cy + 4 + (i / 3) * 92; drawDie(x, y, 80, 6, String(tt.dice[i]), tt.pick[i]); if (tapped(x - 8, y - 4, 96, 90) && !tt.busy && tt.phase == 1) tt.pick[i] = !tt.pick[i]; }
    if (tt.dice.size()) cy += 92 * ((tt.dice.size() + 2) / 3) + 8;
    if (tt.msg.length()) para(tt.msg);
    if (tt.phase == 0) { if (btn("Roll 6 dice", 1, !tt.busy)) tRoll(); }
    else if (tt.phase == 2) { if (btn("Next player", 1, !tt.busy)) { tNext(); return; } }
    else {
      s = tSel(); k = tPicked(); int next = tt.left - k; if (!next) next = 6; bool bank = s && (p.on || tt.pts + s >= 500);
      if (!p.on) para("You need 500 in one turn to get on the board.");
      int b = btnRow({"Keep, roll " + String(next), "Bank " + String(tt.pts + s)}, 1, (s && !tt.busy ? 0 : 1) | (bank && !tt.busy ? 0 : 2)); if (b == 0) tRoll(); if (b == 1) { tBank(); return; }
    }
  }
  for (size_t i = 0; i < tt.ps.size(); i++) para(((int)i == tt.turn && !tt.over ? "> " : "") + tt.ps[i].p.name + ": " + tt.ps[i].score + (tt.ps[i].on ? "" : " (not on yet)"), INK);
  if (card("How to score")) go([] { heading("10,000 scoring"); para("Each 1: 100. Each 5: 50. Three of a kind: the number x 100 (three 1s: 1,000). Each extra die of the same kind doubles it."); para("1-2-3-4-5-6: 1,500. Three pairs: 1,000. Every die you keep must score. If nothing scores you lose that turn's points."); para("Keep all six and you roll all six again. When someone reaches 10,000 everyone else gets one last turn."); });
}
void tenSetup() { playersPage("10,000", "Keep scoring dice and roll the rest, then bank before you roll nothing. First to 10,000 wins.", "Start", [](std::vector<Player> p) { go(tenPage); tStart(p); }); }
