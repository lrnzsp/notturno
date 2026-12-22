// SPDX-License-Identifier: GPL-3.0-only
import SwiftUI
import UIKit

extension Color {
    init(_ h: UInt32) { self.init(.sRGB, red: Double(h >> 16 & 255) / 255, green: Double(h >> 8 & 255) / 255, blue: Double(h & 255) / 255) }
    static let pk = Color(0xFF5FB8), cy = Color(0x3FE3D0), vi = Color(0xA58BFF), ye = Color(0xFFD23F), or = Color(0xFF8A4C)
    static let bianco = Color(0xEDEBF5), grigio = Color(0x8E89A8), lilla = Color(0xA39EBC), fondo = Color(0x07060C), linea = Color(0x322D45), lineaForte = Color(0x5E5780)
    static let tracce: [Color] = [.pk, .cy, .vi, .ye, .or], corsie: [Color] = [.pk, .bianco, .cy, .vi, .ye]
}
extension Font {
    static func jura(_ s: CGFloat, leggero: Bool = false) -> Font { .custom("Jura", fixedSize: s).weight(leggero ? .light : .semibold) }
}

/// Un tasto senza cornice: tutta l'area risponde, premuto si scurisce.
struct Piatto: ButtonStyle {
    func makeBody(configuration c: Configuration) -> some View { c.label.contentShape(Rectangle()).opacity(c.isPressed ? 0.55 : 1) }
}

struct Scelta: View {               // una voce di una fila, sottolineata se scelta
    let testo: String, scelta: Bool, colore: Color
    var misura: CGFloat = 18, larga: CGFloat? = 44, lampeggia = false
    let fai: () -> Void
    var body: some View {
        Button(action: fai) {
            Text(testo).font(.jura(misura)).foregroundStyle(scelta || lampeggia ? colore : .grigio)
                .frame(width: larga, height: 44).frame(maxWidth: larga == nil ? .infinity : nil)
                .overlay(alignment: .bottom) { if scelta { Rectangle().fill(colore).frame(height: 3) } }
                .opacity(lampeggia ? 0.7 : 1)
        }.buttonStyle(Piatto()).accessibilityAddTraits(scelta ? .isSelected : [])
    }
}

struct Freccia: View {
    let segno: String, nome: String, fai: () -> Void
    var body: some View {
        Button(action: fai) { Text(segno).font(.jura(24, leggero: true)).foregroundStyle(Color.grigio).frame(width: 44, height: 44) }
            .buttonStyle(Piatto()).buttonRepeatBehavior(.enabled).accessibilityLabel(nome)
    }
}

/// Il parametro come numero grande con la sua linea: si trascina in orizzontale.
struct Manopola: View {
    let nome: String, colore: Color, valore: Int, da: Int, a: Int, testo: String
    var misura: CGFloat = 44
    let cambia: (Int) -> Void
    @State private var partenza: Int?
    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(nome).font(.jura(13)).tracking(2)
            Text(testo).font(.jura(misura, leggero: true)).monospacedDigit().lineLimit(1).minimumScaleFactor(0.6)
            GeometryReader { g in
                ZStack(alignment: .leading) {
                    Color(0x2A2638)
                    colore.frame(width: g.size.width * CGFloat(valore - da) / CGFloat(max(1, a - da)))
                }
            }.frame(height: 3)
        }
        .foregroundStyle(colore).frame(maxWidth: .infinity, alignment: .leading).contentShape(Rectangle())
        .gesture(DragGesture(minimumDistance: 1).onChanged { g in
            let p = partenza ?? valore; partenza = p
            let v = min(a, max(da, p + Int((g.translation.width - g.translation.height) * CGFloat(a - da) / 180)))
            if v != valore { cambia(v) }
        }.onEnded { _ in partenza = nil })
        .accessibilityElement(children: .ignore).accessibilityLabel(nome).accessibilityValue(testo)
        .accessibilityAdjustableAction { cambia(min(a, max(da, valore + ($0 == .increment ? 1 : -1) * max(1, (a - da) / 20)))) }
    }
}

/// I pad: più dita insieme e nessuna attesa, quindi UIKit. Il disegno sta sotto, in SwiftUI.
struct Dita: UIViewRepresentable {
    let colonne: Int, righe: Int, spazio: CGFloat
    let giu: (Int) -> Void, su: (Int) -> Void
    func makeUIView(context: Context) -> Piano { let v = Piano(); v.isMultipleTouchEnabled = true; v.backgroundColor = .clear; return v }
    func updateUIView(_ v: Piano, context: Context) { v.c = colonne; v.r = righe; v.s = spazio; v.giu = giu; v.su = su }
    static func dismantleUIView(_ v: Piano, coordinator: ()) { v.lasciaTutto() }

    final class Piano: UIView {
        var c = 1, r = 1, s: CGFloat = 0
        var giu: (Int) -> Void = { _ in }, su: (Int) -> Void = { _ in }
        private var dita: [UITouch: (i: Int, su: (Int) -> Void)] = [:]
        private func dove(_ t: UITouch) -> Int? {
            let p = t.location(in: self); guard bounds.contains(p) else { return nil }
            return min(r - 1, Int(p.y / (bounds.height + s) * CGFloat(r))) * c + min(c - 1, Int(p.x / (bounds.width + s) * CGFloat(c)))
        }
        override func touchesBegan(_ t: Set<UITouch>, with e: UIEvent?) { for x in t { if let i = dove(x) { dita[x] = (i, su); giu(i) } } }
        override func touchesEnded(_ t: Set<UITouch>, with e: UIEvent?) { for x in t { if let d = dita.removeValue(forKey: x) { d.su(d.i) } } }
        override func touchesCancelled(_ t: Set<UITouch>, with e: UIEvent?) { touchesEnded(t, with: e) }
        func lasciaTutto() { for d in dita.values { d.su(d.i) }; dita = [:] }
    }
}
