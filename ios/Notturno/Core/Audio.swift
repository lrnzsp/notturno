// SPDX-License-Identifier: GPL-3.0-only
// Dal microfono al campionatore: 22050 Hz, un canale, mu-law a 8 bit (G.711, la tabella di tools/gen_kits.py).
import Foundation

enum Audio {
    static func ulaw(_ x: Float) -> UInt8 {
        var v = Int((x * 32767).rounded())
        let s: UInt8 = v < 0 ? 0x80 : 0
        v = min(32635, abs(v)) + 0x84
        var e = 7
        while e > 0 && v & (1 << (e + 7)) == 0 { e -= 1 }
        return ~(s | UInt8(e) << 4 | UInt8(v >> (e + 3) & 15))
    }

    /// Passa-basso FIR (seno cardinale con finestra di Blackman) e lettura alla nuova frequenza, in un colpo solo:
    /// senza filtro, quello che sta sopra gli 11 kHz tornerebbe giù come un fischio.
    static func ricampiona(_ x: [Float], da: Double, a: Double) -> [Float] {
        guard da != a, !x.isEmpty else { return x }
        let q = da / a, fc = min(1, a / da) * 0.92, meta = Int((24 / fc).rounded(.up)), n = Int(Double(x.count) / q)
        var o = [Float](repeating: 0, count: n)
        x.withUnsafeBufferPointer { p in
            for i in 0..<n {
                let c = Double(i) * q, k0 = Int(c)
                var y = 0.0, g = 0.0
                for k in (k0 - meta + 1)...(k0 + meta) {
                    let d = Double(k) - c, u = d / Double(meta)
                    guard abs(u) < 1 else { continue }
                    let w = 0.42 + 0.5 * cos(.pi * u) + 0.08 * cos(2 * .pi * u)
                    let h = (abs(d) < 1e-9 ? fc : sin(.pi * fc * d) / (.pi * d)) * w
                    g += h
                    if k >= 0 && k < p.count { y += Double(p[k]) * h }
                }
                o[i] = Float(y / g)
            }
        }
        return o
    }

    /// Toglie la continua e il silenzio in testa, porta al volume pieno, sfuma i bordi. nil: non si è sentito niente.
    static func prepara(_ grezzo: [Float], sr: Double, massimo: Int = Campione.max) -> [UInt8]? {
        guard grezzo.count > Int(sr * 0.05) else { return nil }
        let media = grezzo.reduce(0, +) / Float(grezzo.count)
        var x = ricampiona(grezzo.map { $0 - media }, da: sr, a: Campione.sr)
        guard let picco = x.map({ abs($0) }).max(), picco > 0.004 else { return nil }
        let inizio = max(0, (x.firstIndex { abs($0) > picco * 0.06 } ?? 0) - 110)      // 5 ms prima dell'attacco
        let fine = min(x.count, (x.lastIndex { abs($0) > picco * 0.02 } ?? x.count - 1) + 1100)
        x = Array(x[inizio..<fine].prefix(massimo))
        guard x.count > 200 else { return nil }
        let g = 0.92 / picco, s = min(64, x.count / 4)
        for i in x.indices { x[i] *= g }
        for i in 0..<s { let f = Float(i) / Float(s); x[i] *= f; x[x.count - 1 - i] *= f }
        return x.map(ulaw)
    }
}
