// SPDX-License-Identifier: GPL-3.0-only
// Il cavo: SysEx su CoreMIDI. Una domanda alla volta, la risposta porta lo stesso comando.
import CoreMIDI
import Foundation

@MainActor final class Collegamento {
    enum Presenza: Equatable { case nessuno, muto, pronto }
    private(set) var presenza = Presenza.nessuno { didSet { if presenza != oldValue { cambiata?(presenza) } } }
    var cambiata: ((Presenza) -> Void)?

    private var cliente = MIDIClientRef(), uscita = MIDIPortRef(), ingresso = MIDIPortRef()
    private var fm1: MIDIEndpointRef = 0
    private var fonti: Set<MIDIEndpointRef> = []
    private var attesa: (cmd: Cmd, id: Int, k: CheckedContinuation<[UInt8]?, Never>)?
    private var contatore = 0, mancate = 0, cercando = false
    private let ricevitore = Ricevitore()

    init() {
        ricevitore.messaggio = { [weak self] m in Task { @MainActor in self?.arrivato(m) } }
        MIDIClientCreateWithBlock("NOTTURNO" as CFString, &cliente) { [weak self] n in
            guard n.pointee.messageID == .msgSetupChanged else { return }
            Task { @MainActor in self?.controlla() }
        }
        MIDIOutputPortCreate(cliente, "uscita" as CFString, &uscita)
        let r = ricevitore
        MIDIInputPortCreateWithBlock(cliente, "ingresso" as CFString, &ingresso) { lista, _ in r.leggi(lista) }
    }

    /// L'FM-1 è ancora attaccato? Se no, o se non c'era, lo cerca: risponde a HELLO solo NOTTURNO.
    func controlla() {
        if fm1 != 0 && !destinazioni.contains(fm1) { stacca() }
        if presenza != .pronto { Task { await cerca() } }
    }

    private var destinazioni: [MIDIEndpointRef] { (0..<MIDIGetNumberOfDestinations()).map(MIDIGetDestination).filter { $0 != 0 } }
    private func stacca() { fm1 = 0; mancate = 0; presenza = destinazioni.isEmpty ? .nessuno : .muto; rispondi(nil) }

    private func cerca() async {
        guard !cercando, presenza != .pronto else { return }
        cercando = true; defer { cercando = false }
        let vive = Set((0..<MIDIGetNumberOfSources()).map(MIDIGetSource).filter { $0 != 0 })
        for s in vive.subtracting(fonti) { MIDIPortConnectSource(ingresso, s, nil) }
        fonti = vive
        for d in destinazioni {
            fm1 = d
            if let r = await chiedi(.hello, attesa: 0.35, prove: 2), r.count >= 8, r[0] == 1 { mancate = 0; presenza = .pronto; return }
        }
        fm1 = 0; presenza = destinazioni.isEmpty ? .nessuno : .muto
    }

    func manda(_ c: Cmd, _ d: [UInt8]) {
        guard fm1 != 0 else { return }
        let m = Proto.msg(c, d), spazio = m.count + 64
        let p = UnsafeMutableRawPointer.allocate(byteCount: spazio, alignment: 8); defer { p.deallocate() }
        let lista = p.bindMemory(to: MIDIPacketList.self, capacity: 1)
        MIDIPacketListAdd(lista, spazio, MIDIPacketListInit(lista), 0, m.count, m)
        MIDISend(uscita, fm1, lista)
    }

    /// nil: nessuna risposta dopo `prove` tentativi. Le domande si possono ripetere senza danno: il firmware lo prevede.
    func chiedi(_ c: Cmd, _ d: [UInt8] = [], attesa t: Double = 0.4, prove: Int = 3) async -> [UInt8]? {
        for _ in 0..<prove where fm1 != 0 {
            contatore += 1
            let id = contatore
            let r = await withCheckedContinuation { (k: CheckedContinuation<[UInt8]?, Never>) in
                rispondi(nil)
                attesa = (c, id, k)
                manda(c, d)
                DispatchQueue.main.asyncAfter(deadline: .now() + t) { [weak self] in
                    MainActor.assumeIsolated { if self?.attesa?.id == id { self?.rispondi(nil) } }
                }
            }
            if let r { mancate = 0; return r }
        }
        if presenza == .pronto { mancate += 1; if mancate >= 2 { stacca() } }
        return nil
    }

    private func rispondi(_ r: [UInt8]?) { let a = attesa; attesa = nil; a?.k.resume(returning: r) }
    private func arrivato(_ m: [UInt8]) {
        guard let (c, d) = Proto.leggi(m), c == attesa?.cmd else { return }
        rispondi(d)
    }
}

/// Ricompone i SysEx dai pezzi; note, clock e il resto passano oltre. Gira sul filo di CoreMIDI.
private final class Ricevitore: @unchecked Sendable {
    var messaggio: (([UInt8]) -> Void)?
    private var m: [UInt8] = [], dentro = false

    func leggi(_ lista: UnsafePointer<MIDIPacketList>) {
        for p in lista.unsafeSequence() {
            for b in p.bytes() {
                if b == 0xF0 { m = [b]; dentro = true }
                else if b >= 0xF8 { continue }
                else if b == 0xF7 { if dentro { m.append(b); messaggio?(m) }; dentro = false }
                else if b >= 0x80 { dentro = false }
                else if dentro { if m.count < 2048 { m.append(b) } else { dentro = false } }
            }
        }
    }
}
