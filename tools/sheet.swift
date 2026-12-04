// sheet.swift OUT.png COLS CELL_W IMG... : a contact sheet of frames (for checking an
// animation from frames.swift at a glance). Each cell is labelled with its file name.
import AppKit

let a = CommandLine.arguments
let out = a[1], cols = Int(a[2])!, cellW = CGFloat(Double(a[3])!)
let files = Array(a[4...])
guard let first = NSImage(contentsOfFile: files[0]) else { fatalError("cannot read \(files[0])") }
let cellH = (cellW * first.size.height / first.size.width).rounded()
let rows = (files.count + cols - 1) / cols
let w = Int(cellW) * cols, h = Int(cellH) * rows
let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: w, pixelsHigh: h, bitsPerSample: 8,
                           samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                           colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
NSGraphicsContext.saveGraphicsState()
NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
NSColor.black.setFill()
NSRect(x: 0, y: 0, width: w, height: h).fill()
let attrs: [NSAttributedString.Key: Any] = [.font: NSFont.boldSystemFont(ofSize: 11),
                                            .foregroundColor: NSColor.yellow,
                                            .backgroundColor: NSColor.black]
for (i, f) in files.enumerated() {
    guard let img = NSImage(contentsOfFile: f) else { continue }
    let x = CGFloat(i % cols) * cellW, y = CGFloat(h) - CGFloat(i / cols + 1) * cellH
    img.draw(in: NSRect(x: x, y: y, width: cellW, height: cellH))
    (URL(fileURLWithPath: f).deletingPathExtension().lastPathComponent as NSString)
        .draw(at: NSPoint(x: x + 3, y: y + 3), withAttributes: attrs)
}
NSGraphicsContext.restoreGraphicsState()
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: out))
