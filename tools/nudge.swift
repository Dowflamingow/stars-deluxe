// nudge.swift [MINUTES]: keeps the Mac awake and unlocked during long unattended runs.
// Every MINUTES (default 15) it moves the pointer 1 px and back (a real mouse-moved
// event, so the idle timer resets) and logs one line. Stop it with Ctrl-C or kill.
// Posting events may need Accessibility permission for the app that runs it; the
// caller also runs `caffeinate -u` alongside as a fallback.
import CoreGraphics
import Foundation

let minutes = CommandLine.arguments.count > 1 ? Double(CommandLine.arguments[1]) ?? 15 : 15

func nudge() {
    let at = CGEvent(source: nil)?.location ?? .zero
    for p in [CGPoint(x: at.x + 1, y: at.y), at] {
        CGEvent(mouseEventSource: nil, mouseType: .mouseMoved, mouseCursorPosition: p, mouseButton: .left)?
            .post(tap: .cghidEventTap)
        usleep(50_000)
    }
    let f = DateFormatter()
    f.dateFormat = "HH:mm:ss"
    print("\(f.string(from: Date())) nudged at \(Int(at.x)),\(Int(at.y))")
    fflush(stdout)
}

while true {
    nudge()
    Thread.sleep(forTimeInterval: minutes * 60)
}
