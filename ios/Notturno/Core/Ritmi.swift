// SPDX-License-Identifier: GPL-3.0-only
// I trenta ritmi e i dieci kit. Un ritmo diventa 64 passi veri sulla traccia D: l'FM-1 li suona anche senza telefono.
import Foundation

struct Ritmo {
    let famiglia, nome: String
    let bpm, swing: Int
    let colpi: [Character: String]      // strumento -> i passi, in esadecimale

    static let tutti: [Ritmo] = [
        Ritmo(famiglia: "ITALO", nome: "Italo classico", bpm: 118, swing: 50, colpi: ["K": "048c", "C": "4c", "O": "26ae", "H": "01345789bcdf"]),
        Ritmo(famiglia: "ITALO", nome: "Ottavi dritti", bpm: 122, swing: 50, colpi: ["K": "048c", "S": "4c", "H": "02468ace"]),
        Ritmo(famiglia: "ITALO", nome: "Rimshot notturno", bpm: 112, swing: 50, colpi: ["K": "048c", "C": "4c", "O": "26ae", "R": "37b"]),
        Ritmo(famiglia: "ITALO", nome: "Galoppo di tom", bpm: 124, swing: 50, colpi: ["K": "048c", "S": "4c", "H": "02468ace", "I": "d", "M": "e", "L": "f"]),
        Ritmo(famiglia: "ITALO", nome: "Campanaccio", bpm: 116, swing: 50, colpi: ["K": "048c", "C": "4c", "O": "26ae", "B": "0368be"]),
        Ritmo(famiglia: "ITALO", nome: "Autostrada", bpm: 126, swing: 50, colpi: ["K": "048c", "S": "4c", "H": "0123456789abcdef", "O": "6e"]),
        Ritmo(famiglia: "DISCO", nome: "Quattro quarti", bpm: 120, swing: 50, colpi: ["K": "048c", "S": "4c", "O": "26ae"]),
        Ritmo(famiglia: "DISCO", nome: "Disco filante", bpm: 124, swing: 50, colpi: ["K": "048c", "S": "4c", "H": "01345789bcdf", "O": "26ae"]),
        Ritmo(famiglia: "DISCO", nome: "Disco e tom", bpm: 116, swing: 50, colpi: ["K": "048c", "S": "4c", "H": "02468ace", "L": "3b", "M": "6e", "I": "7f"]),
        Ritmo(famiglia: "DISCO", nome: "Disco funk", bpm: 110, swing: 54, colpi: ["K": "068e", "S": "4c", "Z": "7", "H": "0123456789abcdef", "O": "a"]),
        Ritmo(famiglia: "DISCO", nome: "Disco lenta", bpm: 98, swing: 58, colpi: ["K": "048c", "C": "4c", "H": "02468ace"]),
        Ritmo(famiglia: "DISCO", nome: "Pista piena", bpm: 128, swing: 50, colpi: ["K": "048c", "C": "4c", "S": "4c", "P": "048c", "O": "26ae", "H": "13579bdf"]),
        Ritmo(famiglia: "ELECTRO", nome: "Electro base", bpm: 116, swing: 50, colpi: ["K": "06a", "S": "4c", "H": "02468ace"]),
        Ritmo(famiglia: "ELECTRO", nome: "Robot", bpm: 120, swing: 50, colpi: ["K": "036a", "S": "4c", "H": "0123456789abcdef", "B": "2a"]),
        Ritmo(famiglia: "ELECTRO", nome: "Spezzato", bpm: 112, swing: 54, colpi: ["K": "07a", "S": "4c", "H": "02468ac", "O": "e"]),
        Ritmo(famiglia: "ELECTRO", nome: "Computer", bpm: 126, swing: 50, colpi: ["K": "0368b", "C": "4c", "H": "02468ace", "R": "57d"]),
        Ritmo(famiglia: "ELECTRO", nome: "Metallo", bpm: 108, swing: 50, colpi: ["K": "03a", "S": "4c", "P": "02468ace", "B": "6e"]),
        Ritmo(famiglia: "ELECTRO", nome: "Laser", bpm: 130, swing: 50, colpi: ["K": "0369c", "S": "4c", "H": "02468ace", "I": "e"]),
        Ritmo(famiglia: "HOUSE", nome: "House classica", bpm: 122, swing: 50, colpi: ["K": "048c", "C": "4c", "O": "26ae", "H": "08"]),
        Ritmo(famiglia: "HOUSE", nome: "House swing", bpm: 120, swing: 60, colpi: ["K": "048c", "C": "4c", "O": "26ae", "H": "13579bdf", "R": "39"]),
        Ritmo(famiglia: "HOUSE", nome: "Profonda", bpm: 118, swing: 56, colpi: ["K": "048c", "C": "c", "R": "4", "O": "26ae", "H": "7f"]),
        Ritmo(famiglia: "HOUSE", nome: "Magazzino", bpm: 126, swing: 50, colpi: ["K": "048c", "C": "4c", "S": "4c", "H": "0123456789abcdef", "B": "26a"]),
        Ritmo(famiglia: "HOUSE", nome: "Garage", bpm: 130, swing: 62, colpi: ["K": "0a", "S": "4c", "H": "26a", "O": "e", "R": "79"]),
        Ritmo(famiglia: "LENTI", nome: "Ballata", bpm: 84, swing: 50, colpi: ["K": "08a", "S": "4c", "H": "02468ace"]),
        Ritmo(famiglia: "LENTI", nome: "Pioggia", bpm: 92, swing: 54, colpi: ["K": "078", "R": "4c", "H": "02468ac", "O": "e"]),
        Ritmo(famiglia: "LENTI", nome: "Neon lento", bpm: 100, swing: 50, colpi: ["K": "08", "C": "4c", "H": "0123456789abcdef", "M": "e", "L": "f"]),
        Ritmo(famiglia: "LENTI", nome: "Mezzo tempo", bpm: 76, swing: 50, colpi: ["K": "0a", "S": "8", "H": "02468ac", "O": "e"]),
        Ritmo(famiglia: "WAVE", nome: "Motorik", bpm: 140, swing: 50, colpi: ["K": "0268ae", "S": "4c", "H": "02468ace"]),
        Ritmo(famiglia: "WAVE", nome: "Tom scuri", bpm: 148, swing: 50, colpi: ["K": "08a", "S": "4c", "L": "26ae", "H": "048c"]),
        Ritmo(famiglia: "WAVE", nome: "Marcia", bpm: 120, swing: 50, colpi: ["K": "048c", "S": "03468abce"]),
    ]
}

struct Kit {
    let nome, testo: String
    static let tutti: [Kit] = [         // l'ordine di tools/gen_kits.py
        Kit(nome: "ITALO", testo: "il kit di NOTTURNO"), Kit(nome: "NEON", testo: "secco, brillante"), Kit(nome: "VELLUTO", testo: "morbido, scuro"),
        Kit(nome: "CROMO", testo: "metallico"), Kit(nome: "CASSETTA", testo: "sporco, compresso"), Kit(nome: "ABISSO", testo: "cassa lunga"),
        Kit(nome: "GHIACCIO", testo: "sottile, freddo"), Kit(nome: "MOTORE", testo: "duro, saturo"), Kit(nome: "PALAZZETTO", testo: "rullante enorme"),
        Kit(nome: "TASCABILE", testo: "piccolo, giocattolo"),
    ]
}

struct Tamburo {
    let id: Character, nome: String, nota: UInt8
    static let tutti: [Tamburo] = [     // i dodici tasti del kit, dal do
        .init(id: "K", nome: "KICK", nota: 36), .init(id: "R", nome: "RIM", nota: 37), .init(id: "S", nome: "SNARE", nota: 38), .init(id: "C", nome: "CLAP", nota: 39),
        .init(id: "Z", nome: "SNARE 2", nota: 40), .init(id: "L", nome: "TOM L", nota: 41), .init(id: "H", nome: "HAT C", nota: 42), .init(id: "M", nome: "TOM M", nota: 43),
        .init(id: "P", nome: "HAT P", nota: 44), .init(id: "I", nome: "TOM H", nota: 45), .init(id: "O", nome: "HAT O", nota: 46), .init(id: "B", nome: "BELL", nota: 47),
    ]
    static let nota: [Character: UInt8] = Dictionary(uniqueKeysWithValues: tutti.map { ($0.id, $0.nota) })
    static func di(_ n: UInt8) -> Character { tutti[Int(n) % 12].id }
}

struct Corsia {
    let nome: String, chi: String
    static let tutte: [Corsia] = [.init(nome: "CASSA", chi: "K"), .init(nome: "RULLANTE", chi: "SZC"), .init(nome: "HI-HAT", chi: "HOP"), .init(nome: "TOM", chi: "LMI"), .init(nome: "PERCUSS.", chi: "RB")]
    static func di(_ c: Character) -> Int { tutte.firstIndex { $0.chi.contains(c) } ?? 0 }
}

/// Quello che l'app ricorda della batteria di un pattern: da qui nascono i 64 passi.
struct Batteria: Codable, Equatable {
    var ritmo = 0
    var densita = 1                     // 0 essenziale, 1 normale, 2 pieno
    var stacco = 4                      // ogni quante battute, 0 mai
    var spente: Set<Int> = []           // corsie

    func colpi(battuta: Int, passo: Int) -> [Character] {
        let g = Ritmo.tutti[ritmo].colpi, h = Character(String(passo, radix: 16))
        var o: [Character] = []
        if stacco > 0 && battuta % stacco == stacco - 1 && passo >= 12 {
            o.append(Array("SIML")[passo - 12])
            if passo == 12 { o.append("K") }
        } else {
            // quattro voci al massimo per passo: prima quello che regge il ritmo
            for k in "KSCZOHRBPLMI" where g[k]?.contains(h) == true && (densita > 0 || "KSCO".contains(k)) { o.append(k) }
            if densita == 2 {
                if !o.contains("O") && !o.contains("H") { o.append("H") }
                if "3b".contains(h) && !o.contains("R") { o.append("R") }
            }
        }
        return Array(o.filter { !spente.contains(Corsia.di($0)) }.prefix(4))
    }

    var passi: [Passo] {
        (0..<64).map { i in
            let c = colpi(battuta: i / 16, passo: i % 16)
            let forte = c.contains("K") || c.contains("S") || c.contains("C")
            return Passo(note: c.compactMap { Tamburo.nota[$0] }.sorted(), vel: i % 16 == 0 ? 118 : forte ? 110 : i % 4 == 2 ? 96 : 80, gate: 60)
        }
    }
}

/// La scala di la minore: i gradi delle otto righe e le note MIDI.
enum Scala {
    static let semi = [0, 2, 3, 5, 7, 8, 10], nomi = ["A", "B", "C", "D", "E", "F", "G"]
    static let base = [33, 57, 57]      // la più bassa di BASS, SYNTH 1, SYNTH 2
    static func midi(_ traccia: Int, _ grado: Int) -> UInt8 { UInt8(clamping: base[traccia] + semi[grado % 7] + 12 * (grado / 7)) }
    /// Il grado e se la nota è proprio quella (no: sta fra due righe, suonata dai tasti neri).
    static func grado(_ traccia: Int, _ nota: UInt8) -> (Int, Bool) {
        let d = Int(nota) - base[traccia], o = Int((Double(d) / 12).rounded(.down)), r = d - o * 12
        let i = semi.lastIndex { $0 <= r } ?? 0
        return (o * 7 + i, semi[i] == r)
    }
}
