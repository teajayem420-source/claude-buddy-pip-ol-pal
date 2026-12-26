# Runs the real screen.h drawing code on this PC (as Java, so it needs a JDK 11 or newer), checks
# that every page fits, and with -Picture <file.png> saves what the pages look like.
param([string]$Picture = '')
$ErrorActionPreference = 'Stop'
$java = (Get-Command java -ErrorAction SilentlyContinue).Source
if (-not $java) { Write-Host 'Needs Java (a JDK, 11 or newer)'; exit 1 }
$code = Get-Content "$PSScriptRoot\..\WateringTimer\screen.h" -Raw
$code = $code -replace '#pragma once', '' -replace '#define DEGREE.*', '' -replace 'static const uint8_t FONT\[\]', 'static final byte[] FONT' `
  -replace 'static inline', 'static' -replace 'const char \*', 'byte[] ' -replace 'uint8_t \*', 'byte[] ' -replace 'uint8_t', 'byte'
$main = @'
  static int fails = 0, count = 0;
  static void check(String name, boolean ok) { count++; if (!ok) { fails++; System.out.println("FAIL " + name); } }
  static byte[] z(String t) { return java.util.Arrays.copyOf(t.getBytes(java.nio.charset.StandardCharsets.ISO_8859_1), t.length() + 1); }

  public static void main(String[] a) throws Exception {
    String D = "\u007F";
    check("font is complete", FONT.length == 480);
    // Every label with its widest believable value: each must fit, everyday ones in big type.
    String[][] wide = {
      {"Temp", "-40.0", D + "F", "2"}, {"Temp", "185.0", D + "F", "2"}, {"Humid", "100", "%", "2"}, {"Dew pt", "-40.0", D + "F", "2"},
      {"Press", "29.92", "inHg", "2"}, {"Press", "1100", "hPa", "2"}, {"VPD", "57.00", "kPa", "2"}, {"Gas", "12946", "kOhm", "2"},
      {"Gas", "1294612", "kOhm", "1"}, {"Light", "120000", "lux", "2"}, {"UV", "4559.2", "", "2"}, {"Sun", "HARSH", "", "2"},
      {"Moist", "100", "%", "2"}, {"Today", "240.0", "min", "2"}, {"Today", "1440.0", "min", "1"}, {"Probe", "3300", "mV", "2"},
      {"Fan", "OFF", "auto", "2"}, {"Heater", "OFF", "auto", "2"}, {"Lamp", "OFF", "auto", "2"}, {"Total", "5760.0", "min", "1"},
      {"Plan", "PAUSED", "", "2"}, {"Drought", "OFF", "", "2"}, {"Wi-Fi", "-100", "dBm", "2"}, {"Up for", "23h 59m", "", "2"},
      {"Up for", "49d 23h", "", "2"}, {"Memory", "320", "KB", "2"}};
    for (String[] w : wide) for (int r = 0; r < 3; r++) {
      byte[] b = new byte[1024];
      int size = drawRow(b, r, z(w[0]), z(w[1]), z(w[2]));
      check(w[0] + " " + w[1] + " drew at size " + size, size >= Integer.parseInt(w[3]));
      int lo = 128 * (2 + 2 * r), out = 0, in = 0;
      for (int i = 0; i < 1024; i++) if (b[i] != 0) { if (i < lo || i >= lo + 256) out++; else in++; }
      check(w[0] + " stays in row " + r, out == 0 && in > 20);
    }
    for (int i = 1; i < a.length; i++) check("news too long: " + a[i], a[i].length() <= 21);
    check("found the news lines: " + (a.length - 1), a.length > 20);
    // Long names are cut, and never touch the clock or the blue part.
    byte[] h = new byte[1024];
    drawHead(h, z("WWWWWWWWWWWWWWWWWWWW"), z("23:59"), z("W".repeat(31)));
    int gap = 0, blue = 0;
    for (int x = 95; x < 98; x++) gap += h[x] & 255;
    for (int i = 256; i < 1024; i++) blue += h[i] & 255;
    check("title clear of the clock", gap == 0);
    check("head stays yellow", blue == 0);
    if (!a[0].equals("-")) picture(a[0], D);
    System.out.println(count + " screen checks, " + fails + " failed");
    System.exit(fails > 0 ? 1 : 0);
  }

  static void picture(String file, String D) throws Exception {
    String[][] pages = {
      {"AIR", "", "Temp", "72.4", D + "F", "Humid", "48", "%", "Dew pt", "51.6", D + "F"},
      {"AIR 2", "Gas: higher = cleaner", "Press", "29.81", "inHg", "VPD", "1.42", "kPa", "Gas", "84", "kOhm"},
      {"LIGHT", "Overhead may water", "Light", "1240", "lux", "UV", "--", "", "Sun", "OK", ""},
      {"Zone 1", "Watering 4m 12s", "Moist", "34", "%", "Today", "5.5", "min", "Probe", "1656", "mV"},
      {"Zone 2", "Calibrate the probe", "Moist", "--", "%", "Today", "0.0", "min", "Probe", "142", "mV"},
      {"GROW SPACE", "Water: Zone 1", "Fan", "ON", "auto", "Heater", "OFF", "auto", "Lamp", "OFF", "off"},
      {"WATER TODAY", "", "Total", "5.5", "min", "Plan", "ON", "", "Drought", "OFF", ""},
      {"SYSTEM", "192.168.0.105", "Wi-Fi", "-66", "dBm", "Up for", "3d 14h", "", "Memory", "224", "KB"}};
    int s = 3, pw = 128 * s + 24, ph = 64 * s + 24;
    var img = new java.awt.image.BufferedImage(4 * pw, 2 * ph, java.awt.image.BufferedImage.TYPE_INT_RGB);
    var g = img.createGraphics();
    g.setColor(java.awt.Color.DARK_GRAY); g.fillRect(0, 0, 4 * pw, 2 * ph);
    for (int k = 0; k < 8; k++) {
      String[] q = pages[k];
      byte[] b = new byte[1024];
      drawHead(b, z(q[0]), z("14:05"), z(q[1]));
      for (int r = 0; r < 3; r++) drawRow(b, r, z(q[2 + 3 * r]), z(q[3 + 3 * r]), z(q[4 + 3 * r]));
      int ox = 12 + k % 4 * pw, oy = 12 + k / 4 * ph;
      g.setColor(java.awt.Color.BLACK); g.fillRect(ox, oy, 128 * s, 64 * s);
      for (int y = 0; y < 64; y++) for (int x = 0; x < 128; x++) if ((b[x + y / 8 * 128] >> (y % 8) & 1) != 0) {
        g.setColor(y < 16 ? new java.awt.Color(255, 214, 40) : new java.awt.Color(70, 180, 255));
        g.fillRect(ox + x * s, oy + y * s, s, s);
      }
    }
    javax.imageio.ImageIO.write(img, "png", new java.io.File(file));
  }
'@
$ino = Get-Content "$PSScriptRoot\..\WateringTimer\WateringTimer.ino" -Raw
$from = $ino.IndexOf('void zoneNews('); $part = $ino.Substring($from, $ino.IndexOf('bool screenCommand(') - $from)
$news = @([regex]::Matches($part, '(?:\bt = (?:sun \? )?|: |\? |strcpy\(news, )"([^"%]{4,})"') | ForEach-Object { $_.Groups[1].Value })
$file = Join-Path $env:TEMP "WateringScreen$PID.java"
[IO.File]::WriteAllText($file, "class WateringScreen {`n$code`n$main`n}`n", (New-Object Text.UTF8Encoding $false))
$out = if ($Picture) { $Picture } else { '-' }
try { & $java $file $out @news; $code = $LASTEXITCODE } finally { Remove-Item $file }
exit $code
