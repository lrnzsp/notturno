// SPDX-License-Identifier: GPL-3.0-only
// Lo stato dell'app. L'FM-1 è l'originale: l'app ne tiene una copia, la rilegge quando un hash cambia e manda le sue
// modifiche. Un solo giro (`giro`) parla con lo strumento, così una lettura non passa mai davanti a una scrittura.
import Foundation
import Observation

enum Vista: String, CaseIterable { case seq = "SEQ", note = "NOTE", drum = "DRUM", smp = "SAMPLER", pad = "PAD", mixer = "MIXER" }

@MainActor @Observable final class Modello {
    static let nomi = ["BASS", "SYNTH 1", "SYNTH 2", "DRUM KIT", "SAMPLER"]

    // la copia dell'FM-1
    private(set) var presenza = Collegamento.Presenza.nessuno
    private(set) var pronto = false             // la copia è completa
    var stato = Stato()
    private(set) var passi = [[Passo]](repeating: .init(repeating: Passo(), count: 64), count: 4)
    private(set) var meta = [Meta](repeating: Meta(), count: 4)
    private(set) var suoni = [[UInt8]](repeating: .init(repeating: 64, count: 78), count: 4)
    private(set) var campioni = [Campione](repeating: Campione(), count: 8)
    private(set) var onde = [[UInt8]](repeating: [], count: 8)
    private(set) var colpi = Colpi()            // la traccia del campionatore
    private(set) var programmi = [String](repeating: "", count: 99)

    // l'app
    private(set) var vista = Vista.seq
    var battuta = 0
    private(set) var traccia = 1                // lo strumento della pagina NOTE
    var sorgente = 2                            // quello dei pad
    private(set) var slot = 0
    private(set) var cancellata: Int?           // la linea appena svuotata: si può ancora riavere
    var ottave = [0, 0, 0]
    var senzaFM1 = false
    var messaggio = ""
    var elenco: Int?                            // la traccia di cui si sceglie il suono
    private(set) var registra = false
    private(set) var secondi = 0.0
    private(set) var livello: [Float] = []
    private(set) var invio: Double?             // il campione che sta andando all'FM-1, 0...1
    var fonte = Registratore.Fonte.microfono
    private(set) var batterie: [Int: Batteria] = [:]

    @ObservationIgnored private let filo = Collegamento()
    @ObservationIgnored private let reg = Registratore()
    @ObservationIgnored private var azioni: [@MainActor () async -> Void] = []
    @ObservationIgnored private var daMandare: [Int: Set<Int>] = [:]        // traccia -> blocchi da 32 passi
    @ObservationIgnored private var metaDaMandare: Set<Int> = []
    @ObservationIgnored private var colpiDaMandare = false
    @ObservationIgnored private var manopole: [Int: UInt8] = [:]            // traccia * 128 + parametro -> valore
    @ObservationIgnored private var regolazioni: Set<Int> = []
    @ObservationIgnored private var sceltoQui = Date.distantPast
    @ObservationIgnored private var volumi: Set<Int> = []
    @ObservationIgnored private var copia: (passi: [Passo], colpi: Colpi)?
    @ObservationIgnored private var letti = Stato()
    @ObservationIgnored private var rileggi = true
    @ObservationIgnored private var adottaP: Set<Int> = []
    @ObservationIgnored private var adottaS: Set<Int> = []
    @ObservationIgnored private var adottaT = false
    @ObservationIgnored private var adottaC = false
    @ObservationIgnored private var base = (t: Date.distantPast, pos: 0.0)
    @ObservationIgnored private var ciclo: Task<Void, Never>?
    @ObservationIgnored private var inAttesa: (slot: Int, dati: [UInt8], nome: String)?

    init() {
        if let d = UserDefaults.standard.data(forKey: "batterie"), let b = try? JSONDecoder().decode([Int: Batteria].self, from: d) { batterie = b }
        if let v = UserDefaults.standard.string(forKey: "vista"), v != "VIVO" {
            senza(); vista = ["NOTE": .note, "DRUM": .drum, "SMP": .smp, "PAD": .pad, "MIXER": .mixer][v] ?? .seq
        }
        filo.cambiata = { [weak self] p in
            guard let self else { return }
            presenza = p
            if p == .pronto { senzaFM1 = false; ricomincia() } else { ferma() }
        }
    }

    /// Senza FM-1: un pattern d'esempio, per guardare l'app (e per le foto: -vista SEQ|NOTE|DRUM|SMP|PAD|MIXER).
    func senza() {
        senzaFM1 = true
        for (i, n) in [(0, "PAWN ARP"), (8, "NIGHT BASS"), (3, "TRAVEL PAD"), (15, "ITALO KIT")] { programmi[i] = n }
        stato.tempo = 118; stato.prog = [8, 0, 3, 15]; stato.tasti = 1; stato.livelli = [104, 88, 80, 96]
        suoni[3][Int(Param.mode.rawValue)] = Proto.modoDrum; suoni[3][Int(Param.kit.rawValue)] = 0
        batterie[0] = Batteria(); passi[3] = Batteria().passi
        for (b, r) in [0, 5, 3, 6].enumerated() {
            for i in 0..<8 { passi[0][b * 16 + i * 2] = Passo(note: [Scala.midi(0, i % 2 == 0 ? r : r + 7)]) }
            for (j, k) in [0, 3, 6, 8, 11, 14].enumerated() { passi[1][b * 16 + k] = Passo(note: [Scala.midi(1, [r, r + 2, r + 4][j % 3] % 8)]) }
            for i in 0..<8 { passi[2][b * 16 + i] = Passo(note: [r, r + 2, r + 4].map { Scala.midi(2, $0 % 7) }.sorted(), gate: i < 7 ? 127 : 60) }
        }
        for (i, k) in [(0, 0), (10, 1), (26, 1), (32, 0), (42, 1), (58, 0)] { colpi.slot[i] = k }; colpi.toni[26] = 5; colpi.toni[42] = 5
        for (i, n) in ["VOCE AH", "VOCE OH"].enumerated() {
            campioni[i].len = 15000 + i * 3000; campioni[i].nome = n
            onde[i] = (0..<120).map { k -> UInt8 in
                let t = Double(k) / 120, forma: Double = min(1, t * 12) * pow(1 - t, 0.7)
                return UInt8(120 * forma * (0.7 + 0.3 * abs(sin(t * 40))))
            }
        }
    }

    func attiva() { filo.controlla() }
    func pausa() { if registra { fineRegistrazione(tieni: false) } }

    // MARK: il giro

    private func ricomincia() {
        azioni = []; daMandare = [:]; metaDaMandare = []; colpiDaMandare = false; manopole = [:]; regolazioni = []; volumi = []; cancellata = nil
        adottaP = []; adottaS = []; adottaT = false; adottaC = false
        rileggi = true; pronto = false
        ciclo?.cancel()
        ciclo = Task { [weak self] in
            var prossimo = Date.distantPast
            while !Task.isCancelled {
                guard let self, self.presenza == .pronto else { return }
                if await self.scrivi() { continue }
                if Date() >= prossimo { prossimo = Date() + 0.08; await self.leggi() }
                try? await Task.sleep(for: .milliseconds(6))
            }
        }
    }
    private func ferma() { ciclo?.cancel(); ciclo = nil; pronto = false; invio = nil; stato.suona = false }

    /// Una cosa da mandare, se c'è.
    private func scrivi() async -> Bool {
        if !azioni.isEmpty { await azioni.removeFirst()(); return true }
        if let (k, v) = manopole.first {
            manopole[k] = nil
            _ = await filo.chiedi(.setParam, [UInt8(k >> 7), UInt8(k & 127), v]); adottaS.insert(k >> 7)
            return false                        // (fra una manopola e l'altra passa anche la lettura dello stato)
        }
        if let t = volumi.first {
            volumi.remove(t)
            if t == 4 { _ = await filo.chiedi(.smtMix, stato.mixSmp.map { UInt8($0) }); adottaT = true } else { _ = await filo.chiedi(.level, [UInt8(t), UInt8(stato.livelli[t])]) }
            return false
        }
        if let t = metaDaMandare.first { metaDaMandare.remove(t); _ = await filo.chiedi(.setMeta, [UInt8(t)] + meta[t].dati); adottaP.insert(t); return true }
        if let (t, b) = daMandare.first {
            guard let k = b.min() else { daMandare[t] = nil; return true }
            daMandare[t]?.remove(k)
            let p = passi[t][(k * 32)..<(k * 32 + 32)].flatMap(\.byte)
            _ = await filo.chiedi(.setSteps, [UInt8(t)] + Proto.n14(k * 32) + Proto.pack(p)); adottaP.insert(t)
            return true
        }
        if colpiDaMandare { colpiDaMandare = false; let c = colpi; _ = await filo.chiedi(.smtSet, [0] + c.slot.map { UInt8($0 + 1) }); if stato.nuovo { _ = await filo.chiedi(.smtPit, [0] + c.toni.map { UInt8($0 + 64) }) }; adottaT = true; return true }
        if let i = regolazioni.first { regolazioni.remove(i); _ = await filo.chiedi(.smpSet, [UInt8(i)] + campioni[i].regolazioni); adottaC = true; return true }
        if let c = inAttesa, stato.libero, invio == nil { inAttesa = nil; await carica(c.slot, c.dati, c.nome); return true }
        return false
    }

    private var tranquillo: Bool { azioni.isEmpty && daMandare.isEmpty && metaDaMandare.isEmpty && !colpiDaMandare && manopole.isEmpty && regolazioni.isEmpty && volumi.isEmpty }

    private func leggi() async {
        let t0 = Date()
        guard let d = await filo.chiedi(.state), let s = Stato(d) else { return }
        guard tranquillo else { return }        // (qualcosa è cambiato qui nel frattempo: vale quello)
        if s.passo >= 0 {
            let ora = Date(), mezzo = t0.addingTimeInterval(ora.timeIntervalSince(t0) / 2)
            base = (mezzo, Double(s.passo) + s.fraz)
            battutaCorrente(s.passo / 16)
        }
        if s.nuovo && s.tasti == 4 && s.slot != slot && t0 > sceltoQui + 0.2 { slot = s.slot }     // scelto sull'FM-1
        if s.tasti != stato.tasti && s.tasti < 3 && vista == .note { traccia = s.tasti }
        if s != stato { stato = s }
        for t in adottaP { letti.hPassi[t] = s.hPassi[t] }
        for t in adottaS { letti.hSuono[t] = s.hSuono[t] }
        if adottaT { letti.hTraccia = s.hTraccia }
        if adottaC { letti.hCampioni = s.hCampioni }
        adottaP = []; adottaS = []; adottaT = false; adottaC = false
        let tutto = rileggi || s.pattern != letti.pattern
        for t in 0..<4 {
            if tutto || s.hPassi[t] != letti.hPassi[t] { guard await leggiPassi(t) else { return }; letti.hPassi[t] = s.hPassi[t] }
            if tutto || s.hSuono[t] != letti.hSuono[t] {
                guard let r = await filo.chiedi(.getPatch, [UInt8(t)]), r.first == UInt8(t) else { return }
                let v = Proto.unpack(r[1...]); if v.count >= Proto.numParam && !manopole.keys.contains(where: { $0 >> 7 == t }) { suoni[t] = v }
                letti.hSuono[t] = s.hSuono[t]
            }
        }
        if tutto || s.hTraccia != letti.hTraccia {
            guard let r = await filo.chiedi(.smtGet) else { return }
            if let c = Colpi(Proto.unpack(r[...])), !colpiDaMandare { colpi = c }
            letti.hTraccia = s.hTraccia
        }
        if rileggi || s.hCampioni != letti.hCampioni { guard await leggiCampioni() else { return }; letti.hCampioni = s.hCampioni }
        if rileggi {
            var i = 0
            while i < 99 {
                guard let r = await filo.chiedi(.progName, [UInt8(i)]), r.first == UInt8(i) else { return }
                for k in 0..<((r.count - 1) / 10) where i + k < 99 { programmi[i + k] = String(decoding: r[(1 + k * 10)..<(11 + k * 10)], as: UTF8.self).trimmingCharacters(in: .whitespaces) }
                i += 24
            }
        }
        letti.pattern = s.pattern; rileggi = false; pronto = true
    }

    private func leggiPassi(_ t: Int) async -> Bool {
        guard let m = await filo.chiedi(.getMeta, [UInt8(t)]), m.first == UInt8(t), let mm = Meta(m[1...]) else { return false }
        var p: [Passo] = []
        for k in 0..<2 {
            guard let r = await filo.chiedi(.getSteps, [UInt8(t)] + Proto.n14(k * 32) + [32]), r.count > 4, r[0] == UInt8(t), r[1] == UInt8(k * 32) else { return false }
            p += Passo.lista(Proto.unpack(r[4...]))
        }
        if p.count == 64 && daMandare[t] == nil && !metaDaMandare.contains(t) { meta[t] = mm; passi[t] = p }
        return true
    }

    private func leggiCampioni() async -> Bool {
        guard let r = await filo.chiedi(.smpDir) else { return false }
        let c = Campione.lista(r); guard c.count == 8 else { return false }
        for i in 0..<8 where c[i].len != campioni[i].len || c[i].nome != campioni[i].nome || (c[i].pieno && onde[i].isEmpty) {
            guard let p = await filo.chiedi(.smpPeaks, [UInt8(i)], attesa: 0.8), p.first == UInt8(i) else { return false }
            onde[i] = Array(p.dropFirst())
        }
        if regolazioni.isEmpty { campioni = c }
        return true
    }

    private func fai(_ f: @escaping @MainActor () async -> Void) { if presenza == .pronto { azioni.append(f) } }

    // MARK: trasporto

    /// La posizione adesso, in sedicesimi (0..<64), fra una lettura e l'altra. nil: fermo.
    func posizione(_ ora: Date) -> Double? {
        guard stato.suona, stato.passo >= 0 else { return nil }
        let p = base.pos + min(0.6, ora.timeIntervalSince(base.t)) * Double(stato.tempo) / 15
        return p.truncatingRemainder(dividingBy: 64)
    }
    private func battutaCorrente(_ b: Int) { if stato.suona && b != battuta && vista != .note { battuta = b } }

    func suona() { let v = !stato.suona; stato.suona = v; if !v { stato.passo = -1; stato.linea = -1 }; fai { [filo] in _ = await filo.chiedi(.play, [v ? 1 : 0]) } }
    func tempo(_ d: Int) {
        guard !stato.esterno else { messaggio = "IL TEMPO ARRIVA DAL CLOCK ESTERNO"; return }
        let v = min(240, max(40, stato.tempo + d)); stato.tempo = v
        fai { [filo] in _ = await filo.chiedi(.tempo, Proto.n14(v)) }
    }
    /// Cambiare pattern butterebbe via le modifiche: prima si salvano.
    func pattern(_ n: Int) {
        guard n != stato.pattern || stato.coda != 0 else { return }
        guard presenza == .pronto else { stato.pattern = n; return }
        let salva = stato.modificato
        stato.coda = n + 1
        fai { [weak self] in
            guard let self else { return }
            if salva, await !salvaOra() { stato.coda = 0; return }
            _ = await filo.chiedi(.pattern, [UInt8(n)])
        }
    }
    func salva() { fai { [weak self] in _ = await self?.salvaOra() } }
    private func salvaOra() async -> Bool {
        while await scriviModifiche() {}
        guard let r = await filo.chiedi(.save), r.first == Esito.ok.rawValue else { messaggio = "FERMA UN ATTIMO: UN SALVATAGGIO ASPETTA"; return false }
        stato.modificato = false; messaggio = ""
        return true
    }
    private func scriviModifiche() async -> Bool {      // (prima di salvare: quello che è ancora qui)
        guard !(daMandare.isEmpty && metaDaMandare.isEmpty && !colpiDaMandare && manopole.isEmpty && volumi.isEmpty) else { return false }
        let a = azioni; azioni = []; _ = await scrivi(); azioni = a + azioni
        return presenza == .pronto
    }
    func muto(_ t: Int) {
        stato.muti ^= 1 << t; let v: UInt8 = stato.muti >> t & 1 == 1 ? 1 : 0
        fai { [filo] in _ = await filo.chiedi(.mute, [UInt8(t), v]) }
    }

    // MARK: chi suona cosa

    /// I tasti dell'FM-1 suonano questo strumento, e il suo schermo ne mostra le impostazioni.
    func tasti(_ t: Int) {
        stato.tasti = t; if stato.linea >= 0 && stato.linea != t { stato.linea = -1 }
        let d = t == 4 ? [4, UInt8(slot)] : [UInt8(t)]
        fai { [filo] in _ = await filo.chiedi(.keys, d) }
    }
    func tastiFM1() { tasti((stato.tasti + 1) % 5); if vista == .note && stato.tasti < 3 { traccia = stato.tasti } }
    /// Aprire la pagina di uno strumento lo mette sotto i tasti. SEQ, PAD e MIXER lasciano quello che c'è.
    func apri(_ v: Vista) {
        guard v != vista else { return }
        vista = v
        switch v {
        case .note: if stato.tasti < 3 { traccia = stato.tasti } else { tasti(traccia) }
        case .drum: tasti(3)
        case .smp: tasti(4)
        case .pad: if sorgente == stato.tasti { sorgente = stato.tasti == 2 ? 1 : 2 }
        case .seq, .mixer: break
        }
    }
    func strumento(_ t: Int) { traccia = t; tasti(t) }
    /// Nel sequencer: il nome sceglie la linea (e la suona l'FM-1); toccato ancora apre la sua pagina.
    func linea(_ t: Int) { if stato.tasti == t { apri(t < 3 ? .note : t == 3 ? .drum : .smp) } else { tasti(t) } }
    func campione(_ i: Int) { slot = i; sceltoQui = Date(); if vista == .smp || stato.tasti == 4 { tasti(4) } }

    /// Registra dal vivo su una linea quello che si suona sui tasti dell'FM-1 (e sui pad). Da fermo: quattro colpi, poi l'uno.
    func registraLinea(_ t: Int) {
        guard presenza == .pronto else { messaggio = "COLLEGA L'FM-1 PER REGISTRARE"; return }
        guard stato.nuovo else { messaggio = "AGGIORNA IL FIRMWARE DELL'FM-1"; return }
        if stato.linea == t { stato.linea = -1; stato.attesa = false; fai { [filo] in _ = await filo.chiedi(.rec, [UInt8(t), 0]) }; return }
        if t == 4 {
            guard let p = campioni[slot].pieno ? slot : campioni.firstIndex(where: \.pieno) else { apri(.smp); messaggio = "PRIMA REGISTRA UN SUONO"; return }
            campione(p)
        } else { distendi(t) }
        cancellata = nil
        if vista == .note && t < 3 { traccia = t }
        let fermo = !stato.suona
        stato.tasti = t; stato.linea = t; stato.attesa = fermo; stato.suona = true
        messaggio = fermo ? "QUATTRO COLPI, POI SUONA I TASTI DELL'FM-1" : "SUONA I TASTI DELL'FM-1"
        fai { [weak self] in
            guard let self else { return }
            while await scriviModifiche() {}                // (prima la linea distesa, poi REC)
            _ = await filo.chiedi(.rec, [UInt8(t), 1])
        }
    }
    func vuota(_ t: Int) -> Bool { t == 4 ? colpi.vuoti : !(0..<64).contains { passo(t, $0).acceso } }
    func cancella(_ t: Int) {
        guard !vuota(t) else { return }
        if t < 4 { distendi(t) }
        copia = (t < 4 ? passi[t] : [], colpi); cancellata = t; stato.modificato = true
        if t == 4 { colpi = Colpi(); colpiDaMandare = presenza == .pronto } else { passi[t] = .init(repeating: Passo(), count: 64); daMandare[t] = [0, 1] }
        if stato.nuovo { fai { [filo] in _ = await filo.chiedi(.clear, [UInt8(t)]) } }     // (anche le manopole registrate)
    }
    func ripristina() {
        guard let t = cancellata, let c = copia else { return }
        cancellata = nil
        if t == 4 { colpi = c.colpi; colpiDaMandare = presenza == .pronto } else { passi[t] = c.passi; daMandare[t] = [0, 1] }
    }
    func dimenticaCopia() { cancellata = nil; copia = nil }

    // MARK: mixer

    func volume(_ t: Int) -> Int { t == 4 ? stato.mixSmp[0] : stato.livelli[t] }
    func volume(_ t: Int, _ v: Int) {
        let v = min(127, max(0, v)); guard v != volume(t) else { return }
        if t == 4 { stato.mixSmp[0] = v; stato.modificato = true } else { stato.livelli[t] = v }
        if presenza == .pronto { volumi.insert(t) }
    }

    // MARK: note

    /// Le tracce qui sono di quattro battute in sedicesimi: una più corta si ripete fino a riempirle.
    private func distendi(_ t: Int) {
        guard meta[t].len != 64 || meta[t].div != 3 else { return }
        let n = meta[t].len, v = passi[t]
        passi[t] = (0..<64).map { n > 0 ? v[$0 % min(n, 64)] : Passo() }
        meta[t].len = 64; meta[t].div = 3
        metaDaMandare.insert(t); daMandare[t] = [0, 1]
    }
    private func segna(_ t: Int, _ i: Int) { daMandare[t, default: []].insert(i / 32); stato.modificato = true }
    func passo(_ t: Int, _ i: Int) -> Passo { let n = meta[t].len; return n == 0 ? Passo() : passi[t][n < 64 ? i % n : i] }

    func nota(_ t: Int, _ i: Int, _ grado: Int) {
        distendi(t)
        var n = passi[t][i].acceso ? passi[t][i].note : []
        let prima = n.count
        n.removeAll { Scala.grado(t, $0).0 == grado }
        if n.count == prima {
            let m = Scala.midi(t, grado)
            n = t == 0 ? [m] : (n + [m]).suffix(4).sorted()
            assaggia(t, m)
        }
        passi[t][i] = Passo(note: n, vel: passi[t][i].vel, gate: n.isEmpty || passi[t][i].note.isEmpty ? 60 : passi[t][i].gate)
        segna(t, i)
    }
    /// Il dito trascinato: la nota di `da` tenuta fino ad `a`.
    func allunga(_ t: Int, da: Int, a: Int) {
        guard passi[t][da].acceso else { return }
        for i in da...a { passi[t][i] = Passo(note: passi[t][da].note, vel: passi[t][da].vel, gate: i < a ? 127 : 60); segna(t, i) }
        if a + 1 < 64 && a + 1 < (a / 16 + 1) * 16 && passi[t][a + 1].note == passi[t][da].note { passi[t][a + 1] = Passo(); segna(t, a + 1) }
    }
    func accendi(_ t: Int, _ i: Int) {                  // dalla griglia: spegne, o ripete l'ultima nota che trova indietro
        distendi(t)
        if passi[t][i].acceso { passi[t][i] = Passo() } else {
            let n = (1...63).lazy.map { self.passi[t][(i + 64 - $0) % 64] }.first { $0.acceso }?.note ?? [Scala.midi(t, 0)]
            passi[t][i] = Passo(note: n)
        }
        segna(t, i)
    }
    private func assaggia(_ t: Int, _ n: UInt8) {
        guard !stato.suona else { return }
        giu(t, n); Task { try? await Task.sleep(for: .milliseconds(180)); su(t, n) }
    }
    func giu(_ t: Int, _ n: UInt8, vel: UInt8 = 104) { filo.manda(.note, [UInt8(t), n, vel]) }
    func su(_ t: Int, _ n: UInt8) { filo.manda(.note, [UInt8(t), n, 0]) }

    // MARK: suoni

    func valore(_ t: Int, _ p: Param) -> Int { Int(suoni[t][Int(p.rawValue)]) }
    func regola(_ t: Int, _ p: Param, _ v: Int) {
        let b = UInt8(min(127, max(0, v))); guard suoni[t][Int(p.rawValue)] != b else { return }
        suoni[t][Int(p.rawValue)] = b
        if presenza == .pronto { manopole[t << 7 | Int(p.rawValue)] = b }
    }
    func nomeSuono(_ t: Int) -> String { t == 4 ? (campioni[slot].pieno ? campioni[slot].nome : "VUOTO") : t == 3 ? nomeKit : programmi[stato.prog[t]].isEmpty ? "SUONO \(stato.prog[t] + 1)" : programmi[stato.prog[t]] }
    func programma(_ t: Int, _ n: Int) {
        var k = (n + 99) % 99; if k == Proto.progDrum && t < 3 { k += n < stato.prog[t] ? -1 : 1 }
        stato.prog[t] = k
        manopole = manopole.filter { $0.key >> 7 != t }
        fai { [filo] in _ = await filo.chiedi(.loadProg, [UInt8(t), UInt8(k)]) }
    }

    // MARK: batteria

    var batteriaVera: Bool { suoni[3][Int(Param.mode.rawValue)] == Proto.modoDrum }
    var kit: Int { batteriaVera ? min(9, valore(3, .kit)) : -1 }
    var nomeKit: String { kit < 0 ? "NON È UN KIT" : Kit.tutti[kit].nome }
    func scegliKit(_ i: Int) {
        let n = (i + 10) % 10
        if !batteriaVera { programma(3, Proto.progDrum); suoni[3][Int(Param.mode.rawValue)] = Proto.modoDrum }
        suoni[3][Int(Param.kit.rawValue)] = UInt8(n)
        fai { [weak self] in _ = await self?.filo.chiedi(.setParam, [3, Param.kit.rawValue, UInt8(n)]) }
        guard !stato.suona else { return }
        Task { try? await Task.sleep(for: .milliseconds(90)); for k: Character in ["K", "H", "S", "H"] { tamburo(k); try? await Task.sleep(for: .milliseconds(160)) } }
    }
    func tamburo(_ k: Character) { let n = Tamburo.nota[k]!; giu(3, n, vel: 112); su(3, n) }

    /// Il ritmo del pattern, se la traccia è ancora quella che ne è nata (nil: ritoccata a mano o fatta sull'FM-1).
    var batteria: Batteria? {
        guard let b = batterie[stato.pattern], meta[3].len == 64, meta[3].div == 3, zip(b.passi, passi[3]).allSatisfy({ $0.note == ($1.acceso ? $1.note.sorted() : []) }) else { return nil }
        return b
    }
    func cambia(_ f: (inout Batteria) -> Void) {
        guard var b = batteria else { messaggio = "PRIMA SCEGLI UN RITMO"; return }
        f(&b); metti(b)
    }
    func scegliRitmo(_ i: Int) {
        var b = batteria ?? Batteria(); b.ritmo = i; b.spente = []
        metti(b)
        let r = Ritmo.tutti[i]
        for t in 0..<4 { meta[t].swing = r.swing; metaDaMandare.insert(t) }
        if !stato.esterno { tempo(r.bpm - stato.tempo) }
        messaggio = ""
    }
    private func metti(_ b: Batteria) {
        batterie[stato.pattern] = b
        if let d = try? JSONEncoder().encode(batterie) { UserDefaults.standard.set(d, forKey: "batterie") }
        meta[3].len = 64; meta[3].div = 3; meta[3].transp = 0
        passi[3] = b.passi; daMandare[3] = [0, 1]; metaDaMandare.insert(3); stato.modificato = true
    }

    // MARK: campionatore

    var memoria: Double { Double(Campione.settori - campioni.reduce(0) { $0 + $1.settoriUsati }) * 4096 / Campione.sr }
    func colpo(_ i: Int) { colpi.slot[i] = colpi.slot[i] >= 0 ? -1 : slot; colpi.toni[i] = 0; colpiDaMandare = presenza == .pronto; stato.modificato = true }
    func suonaCampione(_ i: Int, semi: Int = 0) { slot = i; sceltoQui = Date(); if campioni[i].pieno { filo.manda(.smpPlay, [UInt8(i), UInt8(64 + semi), 112]) } }
    func regolaCampione(_ f: (inout Campione) -> Void) { guard campioni[slot].pieno else { return }; f(&campioni[slot]); if presenza == .pronto { regolazioni.insert(slot) } }
    func svuota() {
        let i = slot
        guard !stato.suona else { messaggio = "FERMA PER SVUOTARLO"; return }
        fai { [weak self] in
            guard let self else { return }
            let r = await filo.chiedi(.smpDel, [UInt8(i)], attesa: 0.8)
            if r?.first == Esito.ok.rawValue { campioni[i] = Campione(); onde[i] = []; messaggio = "" } else { messaggio = "ANCORA UN ATTIMO: IL SUONO STA FINENDO" }
        }
    }

    func tastoRegistra() {
        if registra { fineRegistrazione(tieni: true); return }
        let posto = min(2, memoria + Double(campioni[slot].settoriUsati) * 4096 / Campione.sr)
        guard posto >= 0.1 else { messaggio = "MEMORIA PIENA: SVUOTA UN CAMPIONE"; return }
        guard invio == nil && inAttesa == nil else { return }
        if stato.suona && fonte == .microfono { suona() }       // (il microfono sentirebbe anche il pattern)
        registra = true; secondi = 0; livello = []; messaggio = ""
        Task {
            do { try await reg.inizia(fonte) }
            catch Registratore.Errore.negato { registra = false; messaggio = "DAI IL PERMESSO DEL MICROFONO NELLE IMPOSTAZIONI"; return }
            catch { registra = false; messaggio = fonte == .fm1 ? "L'AUDIO USB DELL'FM-1 NON C'È" : "IL MICROFONO NON RISPONDE"; return }
            if !registra { reg.ferma(); return }
            while registra {
                secondi = reg.secondi; livello = Array(reg.picchi.suffix(132))
                if secondi >= posto + 0.4 { fineRegistrazione(tieni: true); break }
                try? await Task.sleep(for: .milliseconds(33))
            }
        }
    }
    private func fineRegistrazione(tieni: Bool) {
        guard registra else { return }
        registra = false
        let x = reg.ferma(), sr = reg.sr, i = slot
        guard tieni else { return }
        let max = min(Campione.max, (Campione.settori - campioni.enumerated().reduce(0) { $0 + ($1.offset == i ? 0 : $1.element.settoriUsati) }) * 4096)
        Task {
            guard let d = await Task.detached(operation: { Audio.prepara(x, sr: sr, massimo: max) }).value else { messaggio = "NON HO SENTITO NIENTE"; return }
            inAttesa = (i, d, "REC \(i + 1)")
            if presenza != .pronto { inAttesa = nil; messaggio = "COLLEGA L'FM-1 PER TENERLO" }
            else if stato.suona { suona() }
        }
    }
    private func carica(_ i: Int, _ d: [UInt8], _ nome: String) async {
        invio = 0; defer { invio = nil }
        var r = await filo.chiedi(.smpBegin, [UInt8(i)] + Proto.n21(d.count) + Array(nome.utf8.prefix(10)), attesa: 4, prove: 2)
        if r?.first == Esito.busy.rawValue { inAttesa = (i, d, nome); stato.libero = false; return }
        guard r?.first == Esito.ok.rawValue else { messaggio = r?.first == Esito.full.rawValue ? "MEMORIA PIENA: SVUOTA UN CAMPIONE" : "L'INVIO NON È PARTITO"; return }
        var k = 0
        while k < d.count {
            let n = min(256, d.count - k)
            r = await filo.chiedi(.smpData, Proto.n21(k) + Proto.pack(Array(d[k..<(k + n)])), attesa: 0.6, prove: 5)
            if r?.first == Esito.busy.rawValue { stato.suona = false; _ = await filo.chiedi(.play, [0]); continue }
            guard r?.first == Esito.ok.rawValue else { messaggio = "INVIO INTERROTTO: RIPROVA"; return }
            k += n; invio = Double(k) / Double(d.count)
        }
        r = await filo.chiedi(.smpEnd, Proto.n21(Proto.fnv21(d)), attesa: 1.5, prove: 1)
        letti.hCampioni = -1                    // (rileggere la directory dice com'è andata, anche se la risposta si è persa)
        if let e = r?.first, e != Esito.ok.rawValue { messaggio = "IL CAMPIONE NON È ARRIVATO INTERO: RIPROVA" }
    }
}
