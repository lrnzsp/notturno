// SPDX-License-Identifier: GPL-3.0-only
// Le prove del cuore dell'app contro il firmware vero (tests/host.c): ios/prove.sh
import Foundation

var falliti = 0
func prova(_ ok: Bool, _ cosa: String) { print("  \(ok ? "ok  " : "FAIL") \(cosa)"); if !ok { falliti += 1 } }

struct Host {
    var t = 2600, righe: [String] = []
    mutating func sx(_ c: Cmd, _ d: [UInt8] = [], dt: Int = 10) {
        let m = Proto.msg(c, d); prova1(m.dropFirst().dropLast().allSatisfy { $0 < 128 } && m.count <= 640)
        righe.append("\(t) sx " + m.dropFirst().dropLast().map { String(format: "%02x", $0) }.joined()); t += dt
    }
    func prova1(_ ok: Bool) { if !ok { prova(false, "un messaggio fuori misura") } }
    func gira() -> [(Cmd, [UInt8])] {
        let b = "build/host/swift"
        try! (righe + ["\(t + 500) end"]).joined(separator: "\n").appending("\n").write(toFile: b + ".txt", atomically: true, encoding: .utf8)
        let p = Process(), o = Pipe(); p.executableURL = URL(fileURLWithPath: "build/host/remote"); p.arguments = [b, b + ".txt"]; p.standardOutput = o
        try! p.run(); let d = o.fileHandleForReading.readDataToEndOfFile(); p.waitUntilExit()
        return String(decoding: d, as: UTF8.self).split(separator: "\n").compactMap { r in
            guard let i = r.range(of: "ms  SX ") else { return nil }
            return Proto.leggi(r[i.upperBound...].split(separator: " ").compactMap { UInt8($0, radix: 16) })
        }
    }
}

print("== numeri e pacchetti")
var caso = SystemRandomNumberGenerator()
prova((0..<300).allSatisfy { n in let b = (0..<n).map { _ in UInt8.random(in: 0...255, using: &caso) }; return Proto.unpack(Proto.pack(b)[...]) == b }, "pack e unpack, ogni lunghezza")
func ulawIndietro(_ b: UInt8) -> Int { let c = ~b; var t = Int(c & 15) << 3 + 0x84; t <<= Int(c >> 4 & 7); return c & 0x80 != 0 ? 0x84 - t : t - 0x84 }
prova(stride(from: -32000, through: 32000, by: 37).allSatisfy { abs(ulawIndietro(Audio.ulaw(Float($0) / 32767)) - $0) <= max(8, abs($0) / 24) }, "mu-law avanti e indietro")

print("== ritmi")
let tutte = Ritmo.tutti.indices.flatMap { r in (0...2).flatMap { d in [0, 2, 4].map { Batteria(ritmo: r, densita: d, stacco: $0) } } }
prova(Ritmo.tutti.count == 30 && Kit.tutti.count == 10, "trenta ritmi, dieci kit")
prova(tutte.allSatisfy { $0.passi.count == 64 && $0.passi.allSatisfy { p in p.note.count <= 4 && p.note.allSatisfy { 36...47 ~= $0 } } }, "270 combinazioni: 64 passi, quattro voci al massimo")
prova(Set(Ritmo.tutti.indices.map { Batteria(ritmo: $0).passi.map(\.note) }).count == 30, "tutti diversi")
prova(tutte.filter { $0.densita == 1 && $0.stacco == 0 }.allSatisfy { b in
    let g = Ritmo.tutti[b.ritmo].colpi
    return (0..<16).allSatisfy { i in let h = Character(String(i, radix: 16)), vuole = g.filter { $0.value.contains(h) }.map(\.key); return vuole.count > 4 || Set(b.colpi(battuta: 0, passo: i)) == Set(vuole) }
}, "ogni colpo del disegno c'è")
prova(Batteria(ritmo: 0, spente: [0]).passi.allSatisfy { !$0.note.contains(36) }, "una corsia spenta tace")
prova((0..<22).allSatisfy { g in (0..<3).allSatisfy { Scala.grado($0, Scala.midi($0, g)) == (g, true) } } && Scala.grado(0, 34) == (0, false) && Scala.grado(0, 31).0 == -1, "gradi e note, anche fra le righe e sotto")

print("== il microfono")
func seno(_ f: Double, _ sr: Double, _ s: Double, _ a: Double = 0.3) -> [Float] { (0..<Int(sr * s)).map { Float(a * sin(2 * .pi * f * Double($0) / sr)) } }
func eff(_ x: [Float]) -> Double { sqrt(x.reduce(0.0) { $0 + Double($1 * $1) } / Double(max(1, x.count))) }
let alto = Audio.ricampiona(seno(15000, 48000, 0.2), da: 48000, a: 22050), basso = Audio.ricampiona(seno(5000, 48000, 0.2), da: 48000, a: 22050)
prova(20 * log10(eff(Array(alto[200..<4000])) / 0.2121) < -70, "15 kHz non torna giù (\(Int(20 * log10(eff(Array(alto[200..<4000])) / 0.2121))) dB)")
prova(abs(20 * log10(eff(Array(basso[200..<4000])) / 0.2121)) < 0.2, "5 kHz passa intero")
let voce = [Float](repeating: 0.001, count: 24000) + seno(300, 48000, 0.5, 0.05) + [Float](repeating: 0.001, count: 48000)
let pronto = Audio.prepara(voce, sr: 48000)
prova(pronto != nil && abs(Double(pronto!.count) / 22050 - 0.55) < 0.03 && pronto!.map { abs(ulawIndietro($0)) }.max()! > 28000, "silenzio tolto, volume pieno (\(pronto?.count ?? 0) campioni)")
prova(Audio.prepara([Float](repeating: 0, count: 48000), sr: 48000) == nil, "nel silenzio: niente")
prova(Audio.prepara(seno(200, 48000, 4), sr: 48000)?.count == 44100, "due secondi al massimo")

print("== contro il firmware")
var h = Host()
h.sx(.hello); h.sx(.state); h.sx(.pattern, [4], dt: 60)
let b = Batteria(ritmo: 9, densita: 2, stacco: 2)
var m = Meta(); m.swing = Ritmo.tutti[9].swing
h.sx(.setMeta, [3] + m.dati)
for k in 0..<2 { h.sx(.setSteps, [3] + Proto.n14(k * 32) + Proto.pack(b.passi[(k * 32)..<(k * 32 + 32)].flatMap(\.byte))) }
h.sx(.loadProg, [3, UInt8(Proto.progDrum)]); h.sx(.setParam, [3, Param.kit.rawValue, 7]); h.sx(.getPatch, [3])
h.sx(.getMeta, [3]); for k in 0..<2 { h.sx(.getSteps, [3] + Proto.n14(k * 32) + [32]) }
h.sx(.tempo, Proto.n14(133)); h.sx(.mute, [4, 1]); h.sx(.state)
h.sx(.smpBegin, [2] + Proto.n21(pronto!.count) + Array("REC 3".utf8), dt: 30)
for k in stride(from: 0, to: pronto!.count, by: 256) { h.sx(.smpData, Proto.n21(k) + Proto.pack(Array(pronto![k..<min(k + 256, pronto!.count)])), dt: 4) }
h.sx(.smpEnd, Proto.n21(Proto.fnv21(pronto!)), dt: 30); h.sx(.smpDir); h.sx(.smpPeaks, [2])
for i in stride(from: 0, to: 99, by: 24) { h.sx(.progName, [UInt8(i)]) }
h.sx(.play, [1], dt: 1000); h.sx(.state)
let r = h.gira()
func di(_ c: Cmd) -> [[UInt8]] { r.filter { $0.0 == c }.map(\.1) }
let st = di(.state).compactMap(Stato.init)
prova(di(.hello).first?[0] == 1 && di(.hello).first?[3] == 10, "HELLO")
prova(di(.state)[0].count == Stato.byte + 7 && st.count == 3, "STATE: \(Stato.byte) byte")
prova(st[1].tempo == 133 && st[1].pattern == 4 && st[1].muti == 16 && st[1].modificato && !st[1].suona && st[1].passo == -1, "STATE dopo le modifiche")
prova(st[2].suona && abs(Double(st[2].passo) + st[2].fraz - 133.0 / 15) < 0.4, "la posizione che corre (\(st[2].passo) e \(st[2].fraz))")
prova(di(.getSteps).flatMap { Passo.lista(Proto.unpack($0[4...])) } == b.passi, "un ritmo intero, tornato uguale")
prova(Meta(di(.getMeta)[0][1...]) == m, "lunghezza e swing")
let v = Proto.unpack(di(.getPatch)[0][1...])
prova(v.count == 80 && v[Int(Param.mode.rawValue)] == Proto.modoDrum && v[Int(Param.kit.rawValue)] == 7, "il programma del kit, il kit 7")
let dir = Campione.lista(di(.smpDir)[0])
prova(dir.count == 8 && dir[2].len == pronto!.count && dir[2].nome == "REC 3" && dir[2].b == 100, "un campione dal microfono al campionatore")
prova(di(.smpPeaks)[0].count == 121 && di(.smpPeaks)[0].dropFirst().max()! > 105, "la sua onda")
let nomi = di(.progName).flatMap { q in stride(from: 1, to: q.count - 9, by: 10).map { String(decoding: q[$0..<($0 + 10)], as: UTF8.self) } }
prova(nomi.count == 99 && nomi[Proto.progDrum].hasPrefix("ITALO KIT"), "99 nomi di suoni")
prova(!r.contains { [.setMeta, .setSteps, .setParam, .loadProg, .tempo, .mute, .smpBegin, .smpData, .smpEnd].contains($0.0) && $0.1 != [] && $0.1 != [0] }, "nessun rifiuto")
print(falliti == 0 ? "PROVE APP: passate" : "PROVE APP: \(falliti) FALLITE"); exit(falliti == 0 ? 0 : 1)
