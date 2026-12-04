// motion.swift VIDEO FROM_S TO_S STEP_S X Y W H: mean absolute pixel change between frames
// STEP_S apart inside a rectangle (screen pixels), averaged over the span. A measure of how
// fast scenery moves: twice the animation speed gives a clearly larger number.
import AVFoundation
import AppKit

let a = CommandLine.arguments
let asset = AVURLAsset(url: URL(fileURLWithPath: a[1]))
let gen = AVAssetImageGenerator(asset: asset)
gen.requestedTimeToleranceBefore = .zero
gen.requestedTimeToleranceAfter = .zero
let from = Double(a[2])!, to = Double(a[3])!, step = Double(a[4])!
let rx = Int(a[5])!, ry = Int(a[6])!, rw = Int(a[7])!, rh = Int(a[8])!

func pixels(_ t: Double) -> [UInt8]? {
    guard let cg = try? gen.copyCGImage(at: CMTime(seconds: t, preferredTimescale: 600), actualTime: nil),
          let crop = cg.cropping(to: CGRect(x: rx, y: ry, width: rw, height: rh)) else { return nil }
    var buf = [UInt8](repeating: 0, count: rw * rh * 4)
    let ctx = CGContext(data: &buf, width: rw, height: rh, bitsPerComponent: 8, bytesPerRow: rw * 4,
                        space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    ctx.draw(crop, in: CGRect(x: 0, y: 0, width: rw, height: rh))
    return buf
}

// MEAN=1: print the rectangle's mean brightness per sample instead (for finding a period).
if ProcessInfo.processInfo.environment["MEAN"] != nil {
    var tt = from
    while tt <= to {
        if let p = pixels(tt) {
            var s = 0
            for i in stride(from: 0, to: p.count, by: 4) { s += Int(p[i]) + Int(p[i + 1]) + Int(p[i + 2]) }
            print(String(format: "%.3f", Double(s) / Double(rw * rh * 3)))
        }
        tt += step
    }
    exit(0)
}
var t = from, total = 0.0, n = 0
var prev = pixels(t)
t += step
while t <= to, let p0 = prev, let p1 = pixels(t) {
    var sum = 0
    for i in stride(from: 0, to: p0.count, by: 4) {
        sum += abs(Int(p0[i]) - Int(p1[i])) + abs(Int(p0[i + 1]) - Int(p1[i + 1])) + abs(Int(p0[i + 2]) - Int(p1[i + 2]))
    }
    total += Double(sum) / Double(rw * rh * 3)
    if ProcessInfo.processInfo.environment["EACH"] != nil { print(String(format: "%.2f", Double(sum) / Double(rw * rh * 3)), terminator: " ") }
    n += 1
    prev = p1
    t += step
}
if ProcessInfo.processInfo.environment["EACH"] != nil { print("") }
print(String(format: "mean change per %.3f s: %.2f (over %d pairs)", step, n > 0 ? total / Double(n) : 0, n))
