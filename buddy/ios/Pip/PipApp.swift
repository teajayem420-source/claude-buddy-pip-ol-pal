// Pip's iPhone app: Pip's page (bundled inside the app) full screen, like the Android app.
// Location for food, gas and live weather comes from iOS (asked the first time you use it).
import SwiftUI
import WebKit
import CoreLocation

@main
struct PipApp: App {
    @Environment(\.scenePhase) private var phase
    var body: some Scene {
        WindowGroup {
            PipWebView()
                .ignoresSafeArea(edges: .bottom)
                .background(Color(red: 0.933, green: 0.965, blue: 0.945))
                .onOpenURL { url in PipWeb.shared.open(panel: url.lastPathComponent) }   // pip://open/food from the widget
                .onChange(of: phase, initial: true) { _, now in
                    if now == .active { PipListener.shared.resume() } else { PipListener.shared.pause() }
                }
        }
    }
}

struct PipWebView: UIViewRepresentable {
    func makeUIView(context: Context) -> WKWebView { PipWeb.shared.webView }
    func updateUIView(_ uiView: WKWebView, context: Context) {}
}

final class PipWeb: NSObject, WKNavigationDelegate, WKUIDelegate, WKScriptMessageHandler, CLLocationManagerDelegate {
    static let shared = PipWeb()
    let webView: WKWebView
    private let location = CLLocationManager()
    private var waiting: [Int] = []          // pages asking where you are
    private var loaded = false
    private var pendingPanel: String?

    // the page asks for location through Pip instead of the browser, so iOS asks you just once, as "Pip"
    private static let shim = """
    (function () {
      window.PIP_IOS = true;
      var calls = {}, n = 0;
      window.__pipLoc = function (id, lat, lon, acc, err) {
        var c = calls[id]; delete calls[id]; if (!c) return;
        if (err || lat === null) { if (c[1]) c[1]({ code: 1, message: err || 'Location is off' }); }
        else c[0]({ coords: { latitude: lat, longitude: lon, accuracy: acc }, timestamp: Date.now() });
      };
      var geo = {
        getCurrentPosition: function (ok, fail) { var id = ++n; calls[id] = [ok, fail]; window.webkit.messageHandlers.pipLocation.postMessage(id); },
        watchPosition: function () { return 0; }, clearWatch: function () {}
      };
      // gadgets heard nearby and the link to Pip on the PC: PipListener.swift sends its news to __pipHeard
      var ears = { linked: false, state: 'off', nearby: [], bt: 'ask' };
      var tell = function (m) { window.webkit.messageHandlers.pipListener.postMessage(m); };
      window.__pipHeard = function (s) { ears = s; };
      window.PipListenNative = {
        gadgets: function () { return ears; },
        listen: function () { tell({ do: 'listen' }); },
        status: function () { var s = { linked: ears.linked, state: ears.state, address: ears.address }; if (ears.sent) s.ago = Math.max(0, Math.round((Date.now() - ears.sent) / 1000)); return JSON.stringify(s); },
        link: function (a, c) { ears.state = 'linking'; tell({ do: 'link', address: a, code: c }); return ''; },
        unlink: function () { ears.linked = false; ears.state = 'off'; tell({ do: 'unlink' }); },
        stayAwake: function (on) { tell({ do: 'awake', on: !!on }); }
      };
      try { Object.defineProperty(navigator, 'geolocation', { value: geo, configurable: true }); } catch (e) {}
    })();
    """

    override init() {
        let config = WKWebViewConfiguration()
        config.websiteDataStore = .default()                 // Pip remembers games, prices and stories
        config.allowsInlineMediaPlayback = true
        config.mediaTypesRequiringUserActionForPlayback = []
        config.userContentController.addUserScript(WKUserScript(source: PipWeb.shim, injectionTime: .atDocumentStart, forMainFrameOnly: true))
        webView = WKWebView(frame: .zero, configuration: config)
        super.init()
        config.userContentController.add(self, name: "pipLocation")
        config.userContentController.add(self, name: "pipListener")
        PipListener.shared.onChange = { [weak self] json in
            guard let self = self, self.loaded else { return }
            self.webView.evaluateJavaScript("window.__pipHeard && __pipHeard(\(json))")
        }
        webView.navigationDelegate = self
        webView.uiDelegate = self
        webView.isOpaque = false
        webView.backgroundColor = UIColor(red: 0.933, green: 0.965, blue: 0.945, alpha: 1)
        location.delegate = self
        if let page = Bundle.main.url(forResource: "index", withExtension: "html") {
            webView.loadFileURL(page, allowingReadAccessTo: page.deletingLastPathComponent())
        }
    }

    func open(panel: String) {
        pendingPanel = panel.filter { $0.isLetter }
        deliverPanel()
    }

    private func deliverPanel() {
        guard loaded, let p = pendingPanel else { return }
        pendingPanel = nil
        webView.evaluateJavaScript("setTimeout(function(){ window.pipOpen && pipOpen('\(p)') }, 400)")
    }

    // MARK: page loading and links
    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) { loaded = true; deliverPanel(); PipListener.shared.push() }

    func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        guard let url = action.request.url else { return decisionHandler(.cancel) }
        if url.isFileURL || url.scheme == "about" { return decisionHandler(.allow) }
        UIApplication.shared.open(url)                        // maps and web links open in Maps or Safari
        decisionHandler(.cancel)
    }

    func webView(_ webView: WKWebView, createWebViewWith configuration: WKWebViewConfiguration, for action: WKNavigationAction, windowFeatures: WKWindowFeatures) -> WKWebView? {
        if let url = action.request.url { UIApplication.shared.open(url) }   // target="_blank" links
        return nil
    }

    // MARK: alert / confirm / prompt (the page uses them for gas prices and Pip-Guard)
    private func present(_ alert: UIAlertController) {
        let scene = UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.first
        var top = scene?.windows.first(where: { $0.isKeyWindow })?.rootViewController
        while let next = top?.presentedViewController { top = next }
        top?.present(alert, animated: true)
    }

    func webView(_ webView: WKWebView, runJavaScriptAlertPanelWithMessage message: String, initiatedByFrame frame: WKFrameInfo, completionHandler: @escaping () -> Void) {
        let a = UIAlertController(title: "Pip", message: message, preferredStyle: .alert)
        a.addAction(UIAlertAction(title: "OK", style: .default) { _ in completionHandler() })
        present(a)
    }

    func webView(_ webView: WKWebView, runJavaScriptConfirmPanelWithMessage message: String, initiatedByFrame frame: WKFrameInfo, completionHandler: @escaping (Bool) -> Void) {
        let a = UIAlertController(title: "Pip", message: message, preferredStyle: .alert)
        a.addAction(UIAlertAction(title: "Cancel", style: .cancel) { _ in completionHandler(false) })
        a.addAction(UIAlertAction(title: "OK", style: .default) { _ in completionHandler(true) })
        present(a)
    }

    func webView(_ webView: WKWebView, runJavaScriptTextInputPanelWithPrompt prompt: String, defaultText: String?, initiatedByFrame frame: WKFrameInfo, completionHandler: @escaping (String?) -> Void) {
        let a = UIAlertController(title: "Pip", message: prompt, preferredStyle: .alert)
        a.addTextField { $0.text = defaultText; $0.keyboardType = .decimalPad }
        a.addAction(UIAlertAction(title: "Cancel", style: .cancel) { _ in completionHandler(nil) })
        a.addAction(UIAlertAction(title: "OK", style: .default) { _ in completionHandler(a.textFields?.first?.text) })
        present(a)
    }

    // MARK: location
    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) {
        if message.name == "pipListener" {
            if let m = message.body as? [String: Any] { PipListener.shared.handle(m) }
            return
        }
        guard message.name == "pipLocation", let id = message.body as? Int else { return }
        waiting.append(id)
        switch location.authorizationStatus {
        case .notDetermined: location.requestWhenInUseAuthorization()
        case .denied, .restricted: answer(nil, error: "Location is off for Pip. Turn it on in Settings > Privacy > Location Services > Pip.")
        default: location.requestLocation()
        }
    }

    func locationManagerDidChangeAuthorization(_ manager: CLLocationManager) {
        guard !waiting.isEmpty else { return }
        switch manager.authorizationStatus {
        case .authorizedWhenInUse, .authorizedAlways: manager.requestLocation()
        case .denied, .restricted: answer(nil, error: "Location is off for Pip.")
        default: break
        }
    }

    func locationManager(_ manager: CLLocationManager, didUpdateLocations locations: [CLLocation]) { answer(locations.last, error: nil) }
    func locationManager(_ manager: CLLocationManager, didFailWithError error: Error) { answer(nil, error: "Couldn't find you right now.") }

    private func answer(_ loc: CLLocation?, error: String?) {
        let ids = waiting; waiting = []
        for id in ids {
            let js: String
            if let l = loc {
                js = "__pipLoc(\(id), \(l.coordinate.latitude), \(l.coordinate.longitude), \(l.horizontalAccuracy), null)"
            } else {
                let msg = (error ?? "").replacingOccurrences(of: "'", with: "\\'")
                js = "__pipLoc(\(id), null, null, null, '\(msg)')"
            }
            webView.evaluateJavaScript(js)
        }
    }
}
