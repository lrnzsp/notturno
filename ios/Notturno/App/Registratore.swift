// SPDX-License-Identifier: GPL-3.0-only
// Il microfono. L'FM-1 attaccato è anche una scheda audio USB: iOS prenderebbe quella, quindi la fonte si sceglie qui.
import AVFoundation

@MainActor final class Registratore {
    enum Fonte { case microfono, fm1 }
    enum Errore: Error { case negato, assente }
    private var motore: AVAudioEngine?
    private let nastro = Nastro()
    private(set) var sr = 48000.0

    var secondi: Double { Double(nastro.conta) / sr }
    var picchi: [Float] { nastro.ultimiPicchi }

    func inizia(_ f: Fonte) async throws {
        guard await AVAudioApplication.requestRecordPermission() else { throw Errore.negato }
        let s = AVAudioSession.sharedInstance()
        try s.setCategory(.playAndRecord, mode: .measurement, options: [.mixWithOthers])
        try s.setActive(true)
        let tipo: AVAudioSession.Port = f == .fm1 ? .usbAudio : .builtInMic
        guard let porta = s.availableInputs?.first(where: { $0.portType == tipo }) else { ferma(); throw Errore.assente }
        try s.setPreferredInput(porta)
        let m = AVAudioEngine(), form = m.inputNode.outputFormat(forBus: 0)
        guard form.sampleRate > 0, form.channelCount > 0 else { ferma(); throw Errore.assente }
        sr = form.sampleRate; nastro.vuota(sr: sr)
        let n = nastro
        m.inputNode.installTap(onBus: 0, bufferSize: 1024, format: form) { b, _ in n.aggiungi(b) }
        m.prepare()
        do { try m.start() } catch { m.inputNode.removeTap(onBus: 0); ferma(); throw Errore.assente }
        motore = m
    }

    @discardableResult func ferma() -> [Float] {
        motore?.inputNode.removeTap(onBus: 0); motore?.stop(); motore = nil
        try? AVAudioSession.sharedInstance().setActive(false, options: .notifyOthersOnDeactivation)
        return nastro.prendi()
    }
}

/// Scritto dal filo dell'audio, letto dall'interfaccia.
private final class Nastro: @unchecked Sendable {
    private let l = NSLock()
    private var x: [Float] = [], p: [Float] = [], passo = 800
    func vuota(sr: Double) { l.withLock { x = []; x.reserveCapacity(Int(sr * 3)); p = []; passo = max(1, Int(sr / 60)) } }
    var conta: Int { l.withLock { x.count } }
    var ultimiPicchi: [Float] { l.withLock { p } }
    func prendi() -> [Float] { l.withLock { let r = x; x = []; return r } }
    func aggiungi(_ b: AVAudioPCMBuffer) {
        guard let c = b.floatChannelData else { return }
        let n = Int(b.frameLength), k = Int(b.format.channelCount)
        l.withLock {
            for i in 0..<n {
                var y: Float = 0
                for j in 0..<k { y += c[j][i] }
                x.append(y / Float(k))
            }
            while (p.count + 1) * passo <= x.count { p.append(x[(p.count * passo)..<((p.count + 1) * passo)].map(abs).max() ?? 0) }
        }
    }
}
