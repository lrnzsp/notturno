// SPDX-License-Identifier: GPL-3.0-only
// Il protocollo SysEx fra l'app e NOTTURNO (firmware/src/obv_remote.h). Solo Foundation: si prova anche fuori dall'iPhone.
import Foundation

enum Cmd: UInt8 {
    case hello = 0x10, state, getSteps, setSteps, getMeta, setMeta, getPatch, setParam, loadProg, progName, play, tempo, pattern, mute, level, keys, note, save
    case smpDir, smpSet, smpBegin, smpData, smpEnd, smpDel, smpPlay, smtGet, smtSet, smtMix, smpPeaks, rec, clear, smtPit
}

enum Esito: UInt8 { case ok = 0, bad, busy, full, flash }

enum Param: UInt8 {     // le posizioni nella tabella di obv_params.h
    case noise = 3, fine = 11, cutoff = 12, reso = 13, ampAttack = 24, ampDecay = 25, ampRelease = 27, mode = 38, kit = 51
}

enum Proto {
    static let testa: [UInt8] = [0xF0, 0x7D, 0x4E, 0x54]
    static let numParam = 68, modoDrum: UInt8 = 5, progDrum = 15

    static func msg(_ c: Cmd, _ d: [UInt8] = []) -> [UInt8] { testa + [c.rawValue] + d + [0xF7] }

    /// Comando e dati di una risposta; nil se non è roba nostra.
    static func leggi(_ m: [UInt8]) -> (Cmd, [UInt8])? {
        guard m.count >= 6, Array(m[0..<4]) == testa, m.last == 0xF7, let c = Cmd(rawValue: m[4]) else { return nil }
        return (c, Array(m[5..<(m.count - 1)]))
    }

    /// Sette byte alla volta, preceduti dai loro bit alti.
    static func pack(_ b: [UInt8]) -> [UInt8] {
        var o: [UInt8] = []; o.reserveCapacity(b.count * 8 / 7 + 2)
        var i = 0
        while i < b.count {
            let c = b[i..<min(i + 7, b.count)]
            var hi: UInt8 = 0
            for (j, x) in c.enumerated() { hi |= (x >> 7) << UInt8(j) }
            o.append(hi); for x in c { o.append(x & 0x7F) }
            i += 7
        }
        return o
    }

    static func unpack(_ b: ArraySlice<UInt8>) -> [UInt8] {
        var o: [UInt8] = []; o.reserveCapacity(b.count)
        var i = b.startIndex
        while i < b.endIndex {
            let hi = b[i], e = min(i + 8, b.endIndex)
            var j: UInt8 = 0
            for k in (i + 1)..<max(i + 1, e) { o.append(b[k] | ((hi >> j) & 1) << 7); j += 1 }
            i += 8
        }
        return o
    }

    static func n14(_ v: Int) -> [UInt8] { [UInt8(v & 127), UInt8(v >> 7 & 127)] }
    static func n21(_ v: Int) -> [UInt8] { [UInt8(v & 127), UInt8(v >> 7 & 127), UInt8(v >> 14 & 127)] }
    static func fnv21(_ d: [UInt8]) -> Int {
        var h: UInt32 = 0x811C9DC5
        for b in d { h = (h ^ UInt32(b)) &* 0x01000193 }
        return Int(h & 0x1FFFFF)
    }
}

/// Un passo del sequencer, nove byte come nel firmware.
struct Passo: Equatable {
    var note: [UInt8] = []          // fino a quattro, 1...127
    var vel: UInt8 = 100
    var gate: UInt8 = 60            // 127: legato al passo dopo
    var ratch: UInt8 = 0            // bit 7: spento
    var chance: UInt8 = 100
    var nudge: UInt8 = 0

    var acceso: Bool { !note.isEmpty && ratch & 0x80 == 0 }
    var byte: [UInt8] { (0..<4).map { $0 < note.count ? note[$0] : 0 } + [vel, gate, ratch, chance, nudge] }
    init(note: [UInt8] = [], vel: UInt8 = 100, gate: UInt8 = 60) { self.note = Array(note.prefix(4)); self.vel = vel; self.gate = gate }
    init(byte b: ArraySlice<UInt8>) {
        let a = Array(b)
        note = a[0..<4].filter { $0 != 0 }
        vel = a[4]; gate = a[5]; ratch = a[6]; chance = a[7]; nudge = a[8]
    }
    static func lista(_ b: [UInt8]) -> [Passo] { stride(from: 0, to: b.count - 8, by: 9).map { Passo(byte: b[$0..<($0 + 9)]) } }
}

struct Meta: Equatable {            // lunghezza, valore del passo (3 = sedicesimi), swing 50...75, trasposizione
    var len = 64, div = 3, swing = 50, transp = 0
    var dati: [UInt8] { Proto.n14(len) + [UInt8(div), UInt8(swing), UInt8(transp + 64)] }
    init() {}
    init?(_ d: ArraySlice<UInt8>) {
        let a = Array(d); guard a.count >= 5 else { return nil }
        len = Int(a[0]) | Int(a[1]) << 7; div = Int(a[2]); swing = Int(a[3]); transp = Int(a[4]) - 64
    }
}

/// STATE: quello che l'app chiede una decina di volte al secondo.
struct Stato: Equatable {
    var suona = false, modificato = false, salvataggio = false, libero = false, esterno = false, registra = false
    var tempo = 120, pattern = 0, coda = 0, passo = -1, fraz = 0.0, tasti = 0
    var muti = 0, solo = 0, accese = 15
    var prog = [0, 0, 0, 0], livelli = [100, 100, 100, 100]
    var hPassi = [0, 0, 0, 0], hSuono = [0, 0, 0, 0], hTraccia = 0, hCampioni = 0
    var cpu = 0, picchi = [0, 0, 0, 0, 0]       // (127 = 0 dBFS, legge quadratica)
    var linea = -1, attesa = false, conta = 0   // la traccia che registra (4: il campionatore), se aspetta l'uno, la battuta a vuoto 1...4
    var slot = 0, mixSmp = [100, 0, 0, 0]       // il campione sotto i tasti; volume e mandate del campionatore
    var nuovo = false                           // il firmware sa registrare una linea
    static let byte = 1 + 2 + 2 + 2 + 1 + 3 + 4 + 4 + 8 + 8 + 2 + 2 + 2 + 5

    init() {}
    init?(_ d: [UInt8]) {
        guard d.count >= Stato.byte else { return nil }
        var i = 0
        func u7() -> Int { i += 1; return Int(d[i - 1]) }
        func u14() -> Int { i += 2; return Int(d[i - 2]) | Int(d[i - 1]) << 7 }
        let f = u7()
        suona = f & 1 != 0; modificato = f & 2 != 0; salvataggio = f & 4 != 0; libero = f & 8 != 0; esterno = f & 16 != 0; registra = f & 32 != 0
        tempo = u14(); pattern = u7(); coda = u7()
        let p = u7(); passo = p == 127 ? -1 : p
        fraz = Double(u7()) / 127; tasti = u7()
        muti = u7(); solo = u7(); accese = u7()
        prog = (0..<4).map { _ in u7() }; livelli = (0..<4).map { _ in u7() }
        hPassi = (0..<4).map { _ in u14() }; hSuono = (0..<4).map { _ in u14() }
        hTraccia = u14(); hCampioni = u14(); cpu = u14()
        picchi = (0..<5).map { _ in u7() }
        guard d.count >= Stato.byte + 7 else { return }
        let r = u7(); linea = (r & 7) - 1; attesa = r & 8 != 0; conta = u7()
        slot = u7(); mixSmp = (0..<4).map { _ in u7() }; nuovo = true
    }
}

/// La traccia del campionatore: per ogni sedicesimo lo slot (o -1) e i semitoni con cui è stato suonato.
struct Colpi: Equatable {
    var slot = [Int](repeating: -1, count: 64), toni = [Int](repeating: 0, count: 64)
    init() {}
    init?(_ v: [UInt8]) {
        guard v.count >= 76 else { return nil }
        slot = v[12..<76].map { $0 >= 1 && $0 <= 8 ? Int($0) - 1 : -1 }
        if v.count >= 140 { toni = v[76..<140].map { Int(Int8(bitPattern: $0)) } }
    }
    var vuoti: Bool { slot.allSatisfy { $0 < 0 } }
}

struct Campione: Equatable {        // una riga della directory del campionatore
    var len = 0, a = 0, b = 100, vol = 100, pitch = 0, rev = false, nome = ""
    static let sr = 22050.0, max = 44100, settori = 38
    var pieno: Bool { len > 0 }
    var secondi: Double { Double(len) / Campione.sr }
    var suonati: Double { secondi * Double(b - a) / 100 }
    var settoriUsati: Int { (len + 4095) / 4096 }
    var regolazioni: [UInt8] { [UInt8(a), UInt8(b), UInt8(vol), UInt8(pitch + 64), rev ? 1 : 0] }
    static func lista(_ d: [UInt8]) -> [Campione] {
        stride(from: 0, to: d.count - 17, by: 18).map { i in
            var c = Campione()
            c.len = Int(d[i]) | Int(d[i + 1]) << 7 | Int(d[i + 2]) << 14
            c.a = Int(d[i + 3]); c.b = Int(d[i + 4]); c.vol = Int(d[i + 5]); c.pitch = Int(d[i + 6]) - 64; c.rev = d[i + 7] != 0
            c.nome = String(decoding: d[(i + 8)..<(i + 18)].filter { $0 >= 32 }, as: UTF8.self).trimmingCharacters(in: .whitespaces)
            return c
        }
    }
}
