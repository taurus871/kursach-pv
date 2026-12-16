// Снимок HTML-страницы в PNG через WKWebView:
// snap in.html out.png [ширина] [CSS-селектор] [номер элемента]
import AppKit
import WebKit

let args = CommandLine.arguments
let input = URL(fileURLWithPath: args[1])
let output = URL(fileURLWithPath: args[2])
let width = args.count > 3 ? Double(args[3])! : 1200
let selector = args.count > 4 ? args[4] : ""
let index = args.count > 5 ? Int(args[5])! : 0

class Snap: NSObject, WKNavigationDelegate {
    let web = WKWebView(frame: NSRect(x: 0, y: 0, width: width, height: 800))
    func start() {
        web.navigationDelegate = self
        web.loadFileURL(input, allowingReadAccessTo: input.deletingLastPathComponent())
    }
    func webView(_ w: WKWebView, didFinish _: WKNavigation!) {
        w.evaluateJavaScript("document.documentElement.scrollHeight") { h, _ in
            let height = (h as? Double) ?? 800
            w.frame = NSRect(x: 0, y: 0, width: width, height: height)
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) {
                if selector.isEmpty { self.shoot(w, NSRect(x: 0, y: 0, width: width, height: height)); return }
                let js = "(() => { const r = document.querySelectorAll('\(selector)')[\(index)].getBoundingClientRect();" +
                         " return [r.x - 8, r.y - 8, r.width + 16, r.height + 16]; })()"
                w.evaluateJavaScript(js) { v, e in
                    guard let a = v as? [Double] else { print("элемент не найден: \(String(describing: e))"); exit(1) }
                    self.shoot(w, NSRect(x: a[0], y: a[1], width: a[2], height: a[3]))
                }
            }
        }
    }
    func shoot(_ w: WKWebView, _ rect: NSRect) {
                let cfg = WKSnapshotConfiguration()
                cfg.rect = rect
                w.takeSnapshot(with: cfg) { img, err in
                    guard let img = img, let tiff = img.tiffRepresentation,
                          let rep = NSBitmapImageRep(data: tiff),
                          let png = rep.representation(using: .png, properties: [:]) else {
                        print("ошибка: \(String(describing: err))"); exit(1)
                    }
                    try! png.write(to: output)
                    exit(0)
                }
    }
}

let app = NSApplication.shared
let snap = Snap()
snap.start()
// Страховка: если страница не загрузилась, не висеть бесконечно.
DispatchQueue.main.asyncAfter(deadline: .now() + 20) { print("таймаут загрузки"); exit(2) }
app.run()
