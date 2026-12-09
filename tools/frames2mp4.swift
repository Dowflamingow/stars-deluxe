// frames2mp4.swift DIR OUT.mp4 [FPS] [MBPS]: encode DIR/00000.jpg, 00001.jpg, ... (the desktop
// build's frame-stepped recording, usum-rec.req) as an H.264 MP4, one picture per frame, no audio.
// No extra tools: AVFoundation only.   swift tools/frames2mp4.swift /path/frames out.mp4 60 40
import AVFoundation
import AppKit

let args = CommandLine.arguments
guard args.count >= 3 else {
    print("usage: frames2mp4.swift DIR OUT.mp4 [FPS] [MBPS]"); exit(1)
}
let dir = URL(fileURLWithPath: args[1])
let out = URL(fileURLWithPath: args[2])
let fps = Int32(args.count > 3 ? Int(args[3]) ?? 60 : 60)
let mbps = args.count > 4 ? Int(args[4]) ?? 40 : 40
let names = (try FileManager.default.contentsOfDirectory(atPath: dir.path))
    .filter { $0.hasSuffix(".jpg") }.sorted()
guard let first = names.first, let img0 = NSImage(contentsOf: dir.appendingPathComponent(first)),
      let cg0 = img0.cgImage(forProposedRect: nil, context: nil, hints: nil) else {
    print("no frames in \(dir.path)"); exit(1)
}
let w = cg0.width, h = cg0.height
try? FileManager.default.removeItem(at: out)
let writer = try AVAssetWriter(outputURL: out, fileType: .mp4)
let input = AVAssetWriterInput(mediaType: .video, outputSettings: [
    AVVideoCodecKey: AVVideoCodecType.h264,
    AVVideoWidthKey: w, AVVideoHeightKey: h,
    AVVideoCompressionPropertiesKey: [
        AVVideoAverageBitRateKey: mbps * 1_000_000,
        AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel,
        AVVideoExpectedSourceFrameRateKey: fps,
        AVVideoMaxKeyFrameIntervalKey: fps,
    ],
])
input.expectsMediaDataInRealTime = false
let adaptor = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput: input, sourcePixelBufferAttributes: [
    kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32ARGB,
    kCVPixelBufferWidthKey as String: w, kCVPixelBufferHeightKey as String: h,
])
writer.add(input)
writer.startWriting()
writer.startSession(atSourceTime: .zero)
for (i, name) in names.enumerated() {
    autoreleasepool {
        guard let img = NSImage(contentsOf: dir.appendingPathComponent(name)),
              let cg = img.cgImage(forProposedRect: nil, context: nil, hints: nil),
              let pool = adaptor.pixelBufferPool else { return }
        var pb: CVPixelBuffer?
        CVPixelBufferPoolCreatePixelBuffer(nil, pool, &pb)
        guard let buf = pb else { return }
        CVPixelBufferLockBaseAddress(buf, [])
        let ctx = CGContext(data: CVPixelBufferGetBaseAddress(buf), width: w, height: h,
                            bitsPerComponent: 8, bytesPerRow: CVPixelBufferGetBytesPerRow(buf),
                            space: CGColorSpaceCreateDeviceRGB(),
                            bitmapInfo: CGImageAlphaInfo.noneSkipFirst.rawValue)
        ctx?.draw(cg, in: CGRect(x: 0, y: 0, width: w, height: h))
        CVPixelBufferUnlockBaseAddress(buf, [])
        while !input.isReadyForMoreMediaData { usleep(2000) }
        adaptor.append(buf, withPresentationTime: CMTime(value: CMTimeValue(i), timescale: fps))
    }
}
input.markAsFinished()
let done = DispatchSemaphore(value: 0)
writer.finishWriting { done.signal() }
done.wait()
print(writer.status == .completed ? "wrote \(out.path): \(names.count) frames \(w)x\(h) at \(fps) fps"
                                  : "failed: \(String(describing: writer.error))")
