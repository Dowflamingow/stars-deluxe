// track.swift VIDEO FROM_S TO_S AXIS POS: follows the gold selection (Stars Deluxe's #FFC93C)
// through a screen recording. AXIS "row": the gold span along plugin row POS (0-239);
// "col": along plugin column POS (0-399). Prints a line whenever the span changes.
import AVFoundation
import CoreGraphics

let a = CommandLine.arguments
let gen = AVAssetImageGenerator(asset: AVURLAsset(url: URL(fileURLWithPath: a[1])))
gen.requestedTimeToleranceBefore = .zero
gen.requestedTimeToleranceAfter = .zero
let from = Double(a[2])!, to = Double(a[3])!, axis = a[4], pos = Double(a[5])!
var t = from
var last = ""
while t <= to {
    if let cg = try? gen.copyCGImage(at: CMTime(seconds: t, preferredTimescale: 600), actualTime: nil) {
        let w = cg.width, h = cg.height
        let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4,
                            space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
        ctx.draw(cg, in: CGRect(x: 0, y: 0, width: w, height: h))
        let p = ctx.data!.assumingMemoryBound(to: UInt8.self)
        let s = Double(h) / 240, ox = (Double(w) - 400 * s) / 2
        func gold(_ x: Int, _ y: Int) -> Bool {
            let i = (y * w + x) * 4   // context rows are top-down here
            return p[i] > 230 && p[i + 1] > 180 && p[i + 1] < 215 && p[i + 2] < 90
        }
        var lo = -1, hi = -1
        if axis == "row" {
            let y = Int(pos * s)
            for x in 0..<w where gold(x, y) { if lo < 0 { lo = x }; hi = x }
            if lo >= 0 { lo = Int((Double(lo) - ox) / s); hi = Int((Double(hi) - ox) / s) }
        } else {
            let x = Int(ox + pos * s)
            for y in 0..<h where gold(x, y) { if lo < 0 { lo = y }; hi = y }
            if lo >= 0 { lo = Int(Double(lo) / s); hi = Int(Double(hi) / s) }
        }
        let line = lo < 0 ? "none" : "\(lo)-\(hi)"
        if line != last { print(String(format: "%6.3f s  %@", t, line)); last = line }
    }
    t += 1.0 / 60
}
