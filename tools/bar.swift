// bar.swift VIDEO FROM TO ROW X0 X1: per frame, the run of bright pixels along plugin row ROW
// between plugin columns X0..X1, split by colour: fill (saturated) and trail (near white).
import AVFoundation
import CoreGraphics
let a = CommandLine.arguments
let gen = AVAssetImageGenerator(asset: AVURLAsset(url: URL(fileURLWithPath: a[1])))
gen.requestedTimeToleranceBefore = .zero; gen.requestedTimeToleranceAfter = .zero
let from = Double(a[2])!, to = Double(a[3])!, row = Double(a[4])!, x0 = Double(a[5])!, x1 = Double(a[6])!
var t = from; var last = ""
while t <= to {
  if let cg = try? gen.copyCGImage(at: CMTime(seconds: t, preferredTimescale: 600), actualTime: nil) {
    let w = cg.width, h = cg.height
    let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w*4, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    ctx.draw(cg, in: CGRect(x: 0, y: 0, width: w, height: h))
    let p = ctx.data!.assumingMemoryBound(to: UInt8.self)
    let s = Double(h)/240, ox = (Double(w)-400*s)/2, y = Int(row*s)
    var fill = 0, trail = 0
    for x in Int(ox+x0*s)..<Int(ox+x1*s) {
      let i = (y*w+x)*4; let r = Int(p[i]), g = Int(p[i+1]), b = Int(p[i+2])
      if r > 200 && g > 200 && b > 200 { trail += 1 }
      else if max(r,g,b) > 150 && max(r,g,b) - min(r,g,b) > 80 { fill += 1 }
    }
    let line = "fill \(fill) trail \(trail)"
    if line != last { print(String(format: "%6.3f  ", t) + line); last = line }
  }
  t += 1.0/60
}
