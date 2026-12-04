// frames.swift VIDEO OUTDIR FROM_S TO_S STEP_S: writes PNG frames of a video (for checking
// motion on the device: adb screenrecord, then this). Uses AVFoundation, no extra tools.
import AVFoundation
import AppKit

let a = CommandLine.arguments
let asset = AVURLAsset(url: URL(fileURLWithPath: a[1]))
let gen = AVAssetImageGenerator(asset: asset)
gen.requestedTimeToleranceBefore = .zero
gen.requestedTimeToleranceAfter = .zero
let from = Double(a[3])!, to = Double(a[4])!, step = Double(a[5])!
var t = from, n = 0
while t <= to {
    if let cg = try? gen.copyCGImage(at: CMTime(seconds: t, preferredTimescale: 600), actualTime: nil) {
        let rep = NSBitmapImageRep(cgImage: cg)
        try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: String(format: "%@/f%03d.png", a[2], n)))
    }
    t += step; n += 1
}
print("frames:", n)
