// Veldt.app: a window onto the live world. It starts veldt_live (bundled in
// the app) on your world file, shows its page, and stops it (which saves the
// world) when you quit. If veldt_live is already running on the port, the app
// just shows that one and leaves it running.
//
// Built by tools/mac/build_app.sh with the Command Line Tools' swiftc; no Xcode.

import Cocoa
import WebKit

final class AppDelegate: NSObject, NSApplicationDelegate, NSWindowDelegate, WKUIDelegate, WKNavigationDelegate {
    var window: NSWindow!
    var web: WKWebView!
    var server: Process?
    let port = 8080
    var url: URL { URL(string: "http://127.0.0.1:\(port)/")! }

    var sigterm: DispatchSourceSignal?

    func applicationDidFinishLaunching(_ note: Notification) {
        // A plain `kill` should also stop the world cleanly.
        signal(SIGTERM, SIG_IGN)
        sigterm = DispatchSource.makeSignalSource(signal: SIGTERM, queue: .main)
        sigterm?.setEventHandler { NSApp.terminate(nil) }
        sigterm?.resume()
        buildMenu()
        let config = WKWebViewConfiguration()
        web = WKWebView(frame: .zero, configuration: config)
        web.uiDelegate = self
        web.navigationDelegate = self
        window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 1400, height: 950),
                          styleMask: [.titled, .closable, .miniaturizable, .resizable], backing: .buffered, defer: false)
        window.title = "Veldt"
        window.contentView = web
        window.delegate = self
        window.setFrameAutosaveName("VeldtMain")
        if window.frame.origin == .zero { window.center() }
        window.makeKeyAndOrderFront(nil)
        web.loadHTMLString("<body style='font:15px -apple-system;background:#1d1f1c;color:#ccc;padding:40px'>Starting Veldt…</body>", baseURL: nil)
        NSApp.activate(ignoringOtherApps: true)

        if serverAnswers() { web.load(URLRequest(url: url)); return }
        startServer()
    }

    // fresh: start a new world (veldt_live --new keeps the old file as a
    // unique backup first, and refuses if it cannot).
    func startServer(fresh: Bool = false) {
        let bundle = Bundle.main
        guard let exe = bundle.url(forAuxiliaryExecutable: "veldt_live"),
              let viewer = bundle.resourceURL?.appendingPathComponent("viewer") else { return fail("veldt_live is missing from the app.") }
        let worldPath = (bundle.object(forInfoDictionaryKey: "VeldtWorld") as? String) ?? (NSHomeDirectory() + "/Veldt/out/world.veldt")
        let p = Process()
        p.executableURL = exe
        p.arguments = ["--world", worldPath, "--port", String(port), "--no-open", "--exit-with-parent", "--viewer", viewer.path]
            + (fresh ? ["--new"] : [])
        p.currentDirectoryURL = URL(fileURLWithPath: (worldPath as NSString).deletingLastPathComponent)
        let log = Pipe()
        p.standardOutput = log
        p.standardError = log
        p.terminationHandler = { [weak self] proc in
            let text = String(data: log.fileHandleForReading.availableData, encoding: .utf8) ?? ""
            DispatchQueue.main.async {
                guard let self = self, self.server != nil else { return }
                self.server = nil
                self.fail("veldt_live stopped (code \(proc.terminationStatus)).\n\n\(text)")
            }
        }
        do { try p.run() } catch { return fail("Could not start veldt_live: \(error.localizedDescription)") }
        server = p
        waitForServer(tries: 100)
    }

    func waitForServer(tries: Int) {
        if serverAnswers() { web.load(URLRequest(url: url)); return }
        if tries == 0 { return fail("veldt_live did not answer on port \(port).") }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.1) { [weak self] in
            guard let self = self, self.server != nil else { return }
            self.waitForServer(tries: tries - 1)
        }
    }

    // A quick TCP connect to see if something is listening.
    func serverAnswers() -> Bool {
        let fd = socket(AF_INET, SOCK_STREAM, 0)
        guard fd >= 0 else { return false }
        defer { close(fd) }
        var addr = sockaddr_in()
        addr.sin_family = sa_family_t(AF_INET)
        addr.sin_port = in_port_t(UInt16(port).bigEndian)
        addr.sin_addr.s_addr = inet_addr("127.0.0.1")
        return withUnsafePointer(to: &addr) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { connect(fd, $0, socklen_t(MemoryLayout<sockaddr_in>.size)) == 0 }
        }
    }

    func fail(_ message: String) {
        let esc = message.replacingOccurrences(of: "&", with: "&amp;").replacingOccurrences(of: "<", with: "&lt;")
        // A world file this build cannot read (for example one saved before
        // v23): offer a new world. veldt_live keeps the old file as a backup.
        let offer = message.contains("could not load")
            ? "<p><a href='veldt-action://new-world' style='display:inline-block;padding:8px 14px;background:#c07a3c;color:#fff;border-radius:6px;text-decoration:none'>Start a new world</a> <span style='color:#999'>(the old file is kept as world-before-new.veldt)</span></p>"
            : ""
        web.loadHTMLString("<body style='font:15px -apple-system;background:#1d1f1c;color:#ccc;padding:40px'><pre style='white-space:pre-wrap'>\(esc)</pre>\(offer)</body>", baseURL: nil)
    }

    func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        if action.request.url?.scheme == "veldt-action" {
            decisionHandler(.cancel)
            if action.request.url?.host == "new-world" && server == nil {
                web.loadHTMLString("<body style='font:15px -apple-system;background:#1d1f1c;color:#ccc;padding:40px'>Starting a new world…</body>", baseURL: nil)
                startServer(fresh: true)
            }
            return
        }
        decisionHandler(.allow)
    }

    // Stop veldt_live the way Ctrl-C does, so it saves the world, and wait for it.
    func stopServer() {
        guard let p = server else { return }
        server = nil
        if p.isRunning {
            p.interrupt()
            let deadline = Date().addingTimeInterval(15)
            while p.isRunning && Date() < deadline { usleep(50_000) }
            if p.isRunning { p.terminate() }
        }
    }

    func windowWillClose(_ note: Notification) { NSApp.terminate(nil) }
    func applicationWillTerminate(_ note: Notification) { stopServer() }
    func applicationShouldTerminateAfterLastWindowClosed(_ app: NSApplication) -> Bool { true }

    // The page uses confirm() and prompt(); WKWebView needs these to show them.
    func webView(_ webView: WKWebView, runJavaScriptAlertPanelWithMessage message: String, initiatedByFrame frame: WKFrameInfo,
                 completionHandler: @escaping () -> Void) {
        let a = NSAlert(); a.messageText = message; a.runModal(); completionHandler()
    }
    func webView(_ webView: WKWebView, runJavaScriptConfirmPanelWithMessage message: String, initiatedByFrame frame: WKFrameInfo,
                 completionHandler: @escaping (Bool) -> Void) {
        let a = NSAlert(); a.messageText = message
        a.addButton(withTitle: "OK"); a.addButton(withTitle: "Cancel")
        completionHandler(a.runModal() == .alertFirstButtonReturn)
    }
    func webView(_ webView: WKWebView, runJavaScriptTextInputPanelWithPrompt prompt: String, defaultText: String?,
                 initiatedByFrame frame: WKFrameInfo, completionHandler: @escaping (String?) -> Void) {
        let a = NSAlert(); a.messageText = prompt
        let field = NSTextField(frame: NSRect(x: 0, y: 0, width: 260, height: 24))
        field.stringValue = defaultText ?? ""
        a.accessoryView = field
        a.addButton(withTitle: "OK"); a.addButton(withTitle: "Cancel")
        a.window.initialFirstResponder = field
        completionHandler(a.runModal() == .alertFirstButtonReturn ? field.stringValue : nil)
    }

    func buildMenu() {
        let main = NSMenu()
        let appItem = NSMenuItem(); main.addItem(appItem)
        let appMenu = NSMenu()
        appMenu.addItem(withTitle: "Reload", action: #selector(reload), keyEquivalent: "r")
        appMenu.addItem(.separator())
        appMenu.addItem(withTitle: "Quit Veldt", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        appItem.submenu = appMenu
        let editItem = NSMenuItem(); main.addItem(editItem)
        let edit = NSMenu(title: "Edit")
        edit.addItem(withTitle: "Cut", action: #selector(NSText.cut(_:)), keyEquivalent: "x")
        edit.addItem(withTitle: "Copy", action: #selector(NSText.copy(_:)), keyEquivalent: "c")
        edit.addItem(withTitle: "Paste", action: #selector(NSText.paste(_:)), keyEquivalent: "v")
        edit.addItem(withTitle: "Select All", action: #selector(NSText.selectAll(_:)), keyEquivalent: "a")
        editItem.submenu = edit
        NSApp.mainMenu = main
    }
    @objc func reload() { web.reload() }
}

let app = NSApplication.shared
let delegate = AppDelegate()
app.delegate = delegate
app.setActivationPolicy(.regular)
app.run()
