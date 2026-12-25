// SPDX-License-Identifier: GPL-3.0-only
// L'app intera meno lo schermo: Modello.swift contro il firmware vivo (tests/host.c, OBV_LIVE), in tempo reale.
import Foundation

@MainActor final class Collegamento {
    enum Presenza: Equatable { case nessuno, muto, pronto }
    var presenza = Presenza.nessuno
    var cambiata: ((Presenza) -> Void)?
    static var ultimo: Collegamento!
    let p = Process(), dentro = Pipe(), fuori = Pipe()
    var attesa: (Cmd, Int, CheckedContinuation<[UInt8]?, Never>)?, n = 0, perse = 0, domande: [Cmd: Int] = [:], perdi = 0
    init() {
        Collegamento.ultimo = self
        p.executableURL = URL(fileURLWithPath: "build/host/remote"); p.arguments = ["build/host/vivo"]
        p.environment = ["OBV_LIVE": "1"]; p.standardInput = dentro; p.standardOutput = fuori
        try! p.run()
        let h = fuori.fileHandleForReading
        Thread.detachNewThread {
            var b = Data()
            while true {
                let d = h.availableData; if d.isEmpty { return }
                b.append(d)
                while let i = b.firstIndex(of: 10) {
                    let r = String(decoding: b[b.startIndex..<i], as: UTF8.self); b = Data(b[(i + 1)...])
                    if let q = r.range(of: "ms  SX "), let m = Proto.leggi(r[q.upperBound...].split(separator: " ").compactMap { UInt8($0, radix: 16) }) {
                        DispatchQueue.main.async { MainActor.assumeIsolated { Collegamento.ultimo.arriva(m) } }
                    }
                }
            }
        }
    }
    func riga(_ s: String) { dentro.fileHandleForWriting.write((s + "\n").data(using: .utf8)!) }
    func arriva(_ m: (Cmd, [UInt8])) { if perdi > 0 { perdi -= 1; return }; if let a = attesa, a.0 == m.0 { attesa = nil; a.2.resume(returning: m.1) } }
    func controlla() { if presenza != .pronto { presenza = .pronto; cambiata?(.pronto) } }
    func manda(_ c: Cmd, _ d: [UInt8]) { riga("sx " + Proto.msg(c, d).dropFirst().dropLast().map { String(format: "%02x", $0) }.joined()) }
    func chiedi(_ c: Cmd, _ d: [UInt8] = [], attesa t: Double = 0.4, prove: Int = 3) async -> [UInt8]? {
        domande[c, default: 0] += 1
        for _ in 0..<prove {
            while attesa != nil { try? await Task.sleep(for: .milliseconds(1)) }   // (la prova stessa fa domande, oltre al giro dell'app)
            n += 1; let id = n
            let r = await withCheckedContinuation { (k: CheckedContinuation<[UInt8]?, Never>) in
                attesa = (c, id, k); manda(c, d)
                DispatchQueue.main.asyncAfter(deadline: .now() + t) { MainActor.assumeIsolated { if let a = Collegamento.ultimo.attesa, a.1 == id { Collegamento.ultimo.attesa = nil; a.2.resume(returning: nil) } } }
            }
            if let r { return r }
            perse += 1
        }
        return nil
    }
}

@MainActor final class Registratore {
    enum Fonte { case microfono, fm1 }
    enum Errore: Error { case negato, assente }
    let sr = 48000.0; var t0 = Date(); var picchi: [Float] { [] }
    var secondi: Double { Date().timeIntervalSince(t0) }
    func inizia(_ f: Fonte) async throws { t0 = Date() }
    @discardableResult func ferma() -> [Float] { (0..<Int(secondi * sr)).map { Float(0.2 * sin(2 * .pi * 220 * Double($0) / sr)) } }
}

var falliti = 0
@MainActor func prova(_ ok: Bool, _ cosa: String) { print("  \(ok ? "ok  " : "FAIL") \(cosa)"); if !ok { falliti += 1 } }
@MainActor func aspetta(_ s: Double = 4, _ f: () -> Bool) async -> Bool {
    let fine = Date() + s; while Date() < fine { if f() { return true }; try? await Task.sleep(for: .milliseconds(10)) }; return f()
}
@MainActor func dorme(_ s: Double) async { try? await Task.sleep(for: .seconds(s)) }

@MainActor func tutto() async {
    UserDefaults.standard.removeObject(forKey: "batterie")
    let m = Modello(), c = Collegamento.ultimo!
    print("== l'app e il firmware, in tempo reale")
    await dorme(2.8)
    let t0 = Date(); m.attiva()
    prova(await aspetta { m.pronto }, "collegata, tutto letto in \(Int(Date().timeIntervalSince(t0) * 1000)) ms")
    prova(m.programmi[Proto.progDrum] == "ITALO KIT" && m.programmi.allSatisfy { !$0.isEmpty }, "i nomi dei suoni")
    // si rilegge dallo strumento, da capo, e deve essere uguale a quello che l'app mostra
    func confronta(_ cosa: String) async {
        await dorme(0.6)
        var ok = true
        for t in 0..<4 {
            var p: [Passo] = []
            for k in 0..<2 { p += Passo.lista(Proto.unpack(await gira(.getSteps, [UInt8(t)] + Proto.n14(k * 32) + [32])[4...])) }
            let mm = Meta(await gira(.getMeta, [UInt8(t)])[1...])!, v = Proto.unpack(await gira(.getPatch, [UInt8(t)])[1...])
            if p != m.passi[t] { ok = false; print("       passi \(t)") }
            if mm != m.meta[t] { ok = false; print("       meta \(t) \(mm) \(m.meta[t])") }
            if v[0..<68] != m.suoni[t][0..<68] { ok = false; print("       suono \(t)", (0..<68).filter { v[$0] != m.suoni[t][$0] }) }
        }
        let s = Colpi(Proto.unpack(await gira(.smtGet)[...]))!
        let dir = Campione.lista(await gira(.smpDir))
        if s != m.colpi || dir != m.campioni { print("       campionatore", dir) }
        prova(ok && s == m.colpi && dir == m.campioni, cosa)
    }
    func gira(_ q: Cmd, _ d: [UInt8] = []) async -> [UInt8] {      // (in coda con il giro dell'app: una domanda alla volta)
        while c.attesa != nil { await dorme(0.001) }
        return await c.chiedi(q, d) ?? []
    }
    await confronta("la copia è uguale all'originale")

    m.pattern(3); prova(await aspetta { m.stato.pattern == 3 && m.stato.coda == 0 }, "pattern 4, da fermo")
    await dorme(0.3)
    m.scegliRitmo(3); m.scegliKit(4)
    prova(m.batteria?.ritmo == 3, "il ritmo riconosciuto")
    m.cambia { $0.densita = 2 }; m.cambia { $0.spente = [4] }
    for i in [0, 3, 6, 10, 14, 33] { m.nota(1, i, i % 8) }
    m.nota(1, 0, 4); m.nota(1, 0, 2); m.nota(0, 0, 0); m.allunga(0, da: 0, a: 5); m.accendi(0, 20)
    for v in stride(from: 0, through: 127, by: 3) { m.regola(1, .cutoff, v); m.regola(3, .fine, 127 - v); if v % 9 == 0 { await dorme(0.004) } }
    m.campione(2); m.colpo(0); m.colpo(16); m.muto(2)
    await confronta("una raffica di modifiche: tutte arrivate, l'ultima vince")
    prova(m.stato.muti == 4 && m.stato.tempo == Ritmo.tutti[3].bpm && m.kit == 4 && m.batteria != nil, "muti, tempo, kit")
    prova(m.meta.allSatisfy { $0.swing == Ritmo.tutti[3].swing } && m.passo(0, 3).gate == 127 && m.passo(0, 5).gate == 60, "swing su tutte, la nota lunga")

    m.suona(); prova(await aspetta { m.stato.suona && m.stato.passo >= 0 }, "PLAY")
    await dorme(0.4)
    var salti = 0, prima = m.posizione(Date()) ?? 0
    for _ in 0..<150 { await dorme(0.016); let p = m.posizione(Date()) ?? -9; var d = p - prima; if d < -32 { d += 64 }; if d < -0.35 || d > 0.8 { salti += 1 }; prima = p }
    prova(salti == 0, "la palla corre liscia (\(salti) salti)")
    for r in [8, 20, 28, 11] { m.scegliRitmo(r); m.scegliKit(r % 10); await dorme(0.15) }
    await confronta("quattro ritmi e kit al volo, mentre suona")
    prova(m.stato.suona && m.stato.tempo == Ritmo.tutti[11].bpm, "e non si è fermato")
    let voluti = m.passi
    m.pattern(5); prova(await aspetta(12) { m.stato.pattern == 5 && m.stato.coda == 0 }, "cambio pattern sul giro, con il salvataggio prima")
    await dorme(0.5); prova(m.passi != voluti, "il pattern 6 è un altro")
    m.suona(); prova(await aspetta(6) { !m.stato.suona && !m.stato.salvataggio && m.stato.libero }, "STOP: il salvataggio scritto")
    m.pattern(3); prova(await aspetta { m.stato.pattern == 3 && m.passi == voluti }, "il pattern 4 ritrovato com'era")
    prova(m.batteria?.ritmo == 11, "con il suo ritmo")

    print("== toccato anche sull'FM-1")
    let prog = m.stato.prog[m.stato.tasti]
    c.riga("btn 8"); await dorme(0.2); c.riga("enc 6 1"); await dorme(0.6)
    prova(true, "(programma \(prog) -> \(m.stato.prog[m.stato.tasti]))")
    await confronta("una manopola girata sull'FM-1 si vede nell'app")
    m.tasti(1); prova(await aspetta { m.stato.tasti == 1 }, "i tasti dell'FM-1 su SYNTH 1")
    m.apri(.drum); await dorme(0.3); prova(m.stato.tasti == 3, "la pagina DRUM: i tasti suonano la batteria")
    c.riga("enc 1 1"); prova(await aspetta { m.stato.tasti == 4 }, "ALGORITHM dopo la batteria: il campionatore, e l'app lo vede")
    m.apri(.note); await dorme(0.3); prova(m.stato.tasti == 1 && m.traccia == 1, "la pagina NOTE: di nuovo SYNTH 1")
    c.riga("enc 1 1"); prova(await aspetta { m.traccia == 2 }, "ALGORITHM cambia anche la pagina")
    m.apri(.seq); await dorme(0.3); prova(m.stato.tasti == 2, "SEQ lascia lo strumento che c'è")

    print("== una linea registrata, svuotata, ripresa")
    m.pattern(6); _ = await aspetta(8) { m.stato.pattern == 6 && m.stato.coda == 0 }; await dorme(0.4)
    if m.stato.suona { m.suona(); _ = await aspetta { !m.stato.suona } }
    m.cancella(1); await dorme(0.4); m.dimenticaCopia()
    m.registraLinea(1); prova(await aspetta { m.stato.linea == 1 && m.stato.attesa && m.stato.conta >= 1 }, "REC da fermo: conta quattro colpi")
    prova(await aspetta(6) { m.stato.linea == 1 && !m.stato.attesa && m.stato.passo >= 2 }, "poi registra")
    c.riga("keys 0x80"); await dorme(0.15); c.riga("keys 0"); await dorme(0.3); m.giu(1, 64); await dorme(0.1); m.su(1, 64)
    prova(await aspetta(2) { m.passi[1].flatMap(\.note).sorted() == [64, 72] }, "un tasto dell'FM-1 e un pad dell'app, scritti nella linea e visti qui")
    m.registraLinea(1); prova(await aspetta { m.stato.linea == -1 && m.stato.suona }, "REC ancora: smette, la musica va avanti")
    let presa = m.passi[1]
    m.cancella(1); prova(m.vuota(1), "svuotata"); await confronta("anche sull'FM-1")
    m.ripristina(); await confronta("ANNULLA la riporta"); prova(m.passi[1] == presa, "nota per nota")
    m.apri(.mixer); for v in stride(from: 100, through: 40, by: -3) { m.volume(0, v); m.volume(4, 127 - v); await dorme(0.006) }
    await dorme(0.6); prova(m.stato.livelli[0] == 40 && m.stato.mixSmp[0] == 87, "MIXER: i volumi, bassi e campioni (\(m.stato.livelli[0]), \(m.stato.mixSmp[0]))")
    m.suona(); _ = await aspetta { !m.stato.suona && m.stato.libero }

    print("== il campionatore")
    m.apri(.smp); m.campione(1); m.suona(); _ = await aspetta { m.stato.suona }
    m.tastoRegistra(); await dorme(0.9)
    prova(m.registra && !m.stato.suona, "registra, e la musica si ferma")
    m.tastoRegistra()
    var visto = false
    prova(await aspetta(15) { if m.invio != nil { visto = true }; return m.campioni[1].pieno && !m.onde[1].isEmpty } && visto, "arrivato all'FM-1: \(m.campioni[1].nome), \(m.campioni[1].len) campioni")
    m.regolaCampione { $0.a = 10; $0.b = 90; $0.pitch = -5; $0.rev = true }
    await confronta("inizio, fine, pitch, al contrario")
    m.tastoRegistra(); await dorme(2.9); prova(!m.registra, "a due secondi si ferma da sola")
    prova(await aspetta(15) { m.campioni[1].len == Campione.max }, "e prende il posto di quella di prima")
    prova(await aspetta { m.stato.libero }, "silenzio")
    m.registraLinea(4); prova(await aspetta(6) { m.stato.linea == 4 && !m.stato.attesa && m.stato.passo >= 2 }, "REC sulla linea del campionatore")
    c.riga("keys 0x400"); await dorme(0.1); c.riga("keys 0"); prova(await aspetta(2) { zip(m.colpi.slot, m.colpi.toni).contains { $0 == 1 && $1 == 15 } }, "suonato dai tasti, con la sua intonazione")
    m.cancella(4); await dorme(0.2); m.ripristina(); await confronta("svuotato e ripreso, intonazione compresa")
    m.suona(); _ = await aspetta { !m.stato.suona && m.stato.libero }
    m.svuota(); prova(await aspetta { !m.campioni[1].pieno }, "svuotato"); await confronta("e la memoria lo sa")

    print("== risposte perse per strada")
    c.perdi = 2; m.nota(2, 9, 3); m.regola(2, .reso, 77); await dorme(1.4); c.perdi = 1; m.colpo(40); await dorme(1.2)
    await confronta("tre risposte perse: si ripete e torna tutto")
    let q = c.domande[.getSteps]!, g = c.domande[.getPatch]!; await dorme(1.5)
    prova(c.domande[.getSteps]! == q && c.domande[.getPatch]! == g, "a riposo legge solo lo stato")
    prova(m.messaggio.isEmpty, "nessun avviso rimasto (\(m.messaggio))")
    c.riga("end"); c.p.waitUntilExit()
}

Task { @MainActor in await tutto(); print(falliti == 0 ? "PROVE MODELLO: passate" : "PROVE MODELLO: \(falliti) FALLITE"); exit(falliti == 0 ? 0 : 1) }
RunLoop.main.run()
