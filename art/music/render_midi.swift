// render_midi.swift EVENTS.json OUT.caf [SECONDS]: (superseded by render.py, which makes the bundled
// file with GeneralUser GS and a mix) render the title theme offline through macOS's
// built-in General MIDI bank (gs_instruments.dls) with a hall reverb, to AAC. Notes are started and
// stopped at their exact sample from the event list compose_title.py writes (AVAudioSequencer
// doesn't keep time when an engine renders faster than real time). A preview of the score: the
// MIDI file is the deliverable for better instruments (GarageBand / a DAW).
import AVFoundation
import Foundation

let args = CommandLine.arguments
guard args.count >= 3 else { print("usage: render_midi EVENTS.json OUT.caf [SECONDS]"); exit(2) }
struct Score: Decodable { let seconds: Double; let programs: [[Program]]; let events: [[Double]] }
enum Program: Decodable {
    case n(Int), b(Bool)
    init(from d: Decoder) throws {
        let c = try d.singleValueContainer()
        if let v = try? c.decode(Int.self) { self = .n(v) } else { self = .b(try c.decode(Bool.self)) }
    }
}
let score = try! JSONDecoder().decode(Score.self, from: Data(contentsOf: URL(fileURLWithPath: args[1])))
let outURL = URL(fileURLWithPath: args[2])
let bank = URL(fileURLWithPath: "/System/Library/Components/CoreAudio.component/Contents/Resources/gs_instruments.dls")
let rate = 48000.0

let engine = AVAudioEngine()
let format = AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2)!
try! engine.enableManualRenderingMode(.offline, format: format, maximumFrameCount: 4096)
let reverb = AVAudioUnitReverb()
reverb.loadFactoryPreset(.largeHall)
reverb.wetDryMix = 26
engine.attach(reverb)
// The reverb has one input: the instruments meet in a mixer first (connected straight to the
// reverb, each one replaced the last and only the final track was heard).
let bus = AVAudioMixerNode()
engine.attach(bus)
engine.connect(bus, to: reverb, format: format)
engine.connect(reverb, to: engine.mainMixerNode, format: format)

var samplers: [AVAudioUnitSampler] = []
for p in score.programs {
    var program = 0, drums = false
    if case .n(let v) = p[0] { program = v }
    if p.count > 1, case .b(let d) = p[1] { drums = d }
    let s = AVAudioUnitSampler()
    engine.attach(s)
    engine.connect(s, to: bus, fromBus: 0, toBus: bus.nextAvailableInputBus, format: format)
    try! s.loadSoundBankInstrument(at: bank, program: UInt8(program),
                                   bankMSB: UInt8(drums ? kAUSampler_DefaultPercussionBankMSB : kAUSampler_DefaultMelodicBankMSB),
                                   bankLSB: UInt8(kAUSampler_DefaultBankLSB))
    samplers.append(s)
}
engine.mainMixerNode.outputVolume = 0.85
try! engine.start()
let blocks = samplers.map { $0.auAudioUnit.scheduleMIDIEventBlock! }

let seconds = args.count > 3 ? Double(args[3])! : score.seconds + 3
let total = AVAudioFramePosition(seconds * rate)
let chunk: AVAudioFrameCount = 128
func render() {   // in a function: the file is closed and finalised when it returns
    // Uncompressed (AAC writes from 128-frame buffers came out silent after the first seconds);
    // afconvert makes the .m4a afterwards.
    let file = try! AVAudioFile(forWriting: outURL, settings: format.settings)
    let buffer = AVAudioPCMBuffer(pcmFormat: engine.manualRenderingFormat, frameCapacity: chunk)!
    var next = 0
    while engine.manualRenderingSampleTime < total {
        let now = Double(engine.manualRenderingSampleTime) / rate
        while next < score.events.count && score.events[next][0] <= now {
            let e = score.events[next]
            // Through the unit's own MIDI event block, at once in render time (startNote/stopNote
            // stamp events with the wall clock, and offline rendering outruns it: later notes
            // were lost).
            let block = blocks[Int(e[1])]
            var bytes: [UInt8] = [e[2] == 1 ? 0x90 : 0x80, UInt8(e[3]), UInt8(e[2] == 1 ? e[4] : 0)]
            block(AUEventSampleTimeImmediate, 0, 3, &bytes)
            next += 1
        }
        let frames = min(AVAudioFrameCount(total - engine.manualRenderingSampleTime), chunk)
        let status = try! engine.renderOffline(frames, to: buffer)
        if status == .success { try! file.write(from: buffer) } else if status == .error { print("render error"); exit(1) }
    }
}
render()
engine.stop()
print("\(outURL.path) \(String(format: "%.1f", seconds)) s")
