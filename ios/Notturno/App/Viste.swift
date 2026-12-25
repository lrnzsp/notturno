// SPDX-License-Identifier: GPL-3.0-only
// Le sei schermate, misure dal disegno. Le griglie sono Canvas: un solo strato da ridisegnare, non centinaia di viste.
import SwiftUI

// MARK: SEQ

struct VistaSeq: View {
    let m: Modello
    var body: some View {
        VStack(spacing: 0) {
            Strada(m: m).frame(height: 34)
            ForEach(0..<5, id: \.self) { t in Spacer(minLength: 0); RigaTraccia(m: m, t: t) }
            Spacer(minLength: 0)
            HStack(spacing: 0) {
                Text("BATTUTA").foregroundStyle(Color.grigio).frame(width: 98, alignment: .leading)
                ForEach(0..<4, id: \.self) { b in Scelta(testo: "\(b + 1)", scelta: m.battuta == b, colore: .bianco) { m.battuta = b } }
                Spacer()
                if m.stato.modificato && m.presenza == .pronto {
                    Button(action: m.salva) { Text("SALVA").tracking(1.5).foregroundStyle(Color.cy).frame(width: 70, height: 44) }.buttonStyle(Piatto())
                }
                Spacer()
                Text("PATTERN").foregroundStyle(Color.grigio).padding(.trailing, 10)
                ForEach(0..<8, id: \.self) { p in Scelta(testo: "\(p + 1)", scelta: m.stato.pattern == p, colore: .ye, larga: 38, lampeggia: m.stato.coda == p + 1) { m.pattern(p) } }
            }.frame(height: 44)
        }
    }
}

struct Strada: View {               // la palla corre sui sedici passi
    let m: Modello
    var body: some View {
        ZStack(alignment: .topLeading) {
            Path { p in
                p.move(to: .init(x: 218, y: 31)); p.addLine(to: .init(x: 756, y: 31))
                for i in 0..<4 { p.move(to: .init(x: 218 + CGFloat(i) * 134.4, y: 25)); p.addLine(to: .init(x: 218 + CGFloat(i) * 134.4, y: 31)) }
            }.stroke(Color.vi.opacity(0.6), lineWidth: 1.5)
            TimelineView(.animation(paused: !m.stato.suona)) { tl in
                let p = m.posizione(tl.date).map { $0.truncatingRemainder(dividingBy: 16) }, f = (p ?? 0).truncatingRemainder(dividingBy: 1)
                let x = 234 + CGFloat(p ?? 0) * 33.6
                Palla(colore: .cy, giro: Double(x) / 22, raggio: 9, luce: p == nil ? 0.7 : 1 - 0.6 * f).frame(width: 40, height: 40)
                    .position(x: min(x, 756), y: 20 - (p == nil ? 0 : abs(sin(.pi * f)) * 7))
            }
        }
    }
}

struct RigaTraccia: View {
    let m: Modello, t: Int
    var body: some View {
        let c = Color.tracce[t], muta = m.stato.muti >> t & 1 == 1, mia = m.stato.tasti == t
        HStack(spacing: 0) {
            Button { m.linea(t) } label: {              // scelta: piena, la suonano i tasti dell'FM-1
                VStack(alignment: .leading, spacing: 2) {
                    HStack(spacing: 5) {
                        Text(Modello.nomi[t]).font(.jura(14)).tracking(1.2)
                        if mia { Tastiera().stroke(Color.fondo, lineWidth: 1).frame(width: 16, height: 10) }
                    }
                    Text(t == 4 ? "CAMPIONE \(m.slot + 1)" : m.nomeSuono(t)).font(.jura(11)).foregroundStyle(mia ? Color.fondo : .lilla)
                }.lineLimit(1).foregroundStyle(mia ? Color.fondo : c).padding(.leading, 6).frame(width: 100, height: 44, alignment: .leading).background(mia ? c : .clear, ignoresSafeAreaEdges: [])
            }.buttonStyle(Piatto()).accessibilityHint(mia ? "Apre la sua pagina" : "La suonano i tasti dell'FM-1").accessibilityAddTraits(mia ? .isSelected : [])
            TastoRec(m: m, t: t).frame(width: 40, height: 44)
            Button { m.muto(t) } label: {
                Text("M").font(.jura(13)).foregroundStyle(muta ? Color.fondo : c).frame(width: 26, height: 26).background(muta ? c : .clear, ignoresSafeAreaEdges: []).border(c, width: 1.5).frame(width: 38, height: 44)
            }.buttonStyle(Piatto()).accessibilityLabel("Muto \(Modello.nomi[t])").accessibilityAddTraits(muta ? .isSelected : [])
            TastoCancella(m: m, t: t).frame(width: 40, height: 44)
            Canvas { g, _ in disegna(&g, c) }.frame(width: 538, height: 44).contentShape(Rectangle())
                .onTapGesture { p in tocca(min(15, max(0, Int(p.x / 33.6)))) }
                .accessibilityElement().accessibilityLabel("Passi di \(Modello.nomi[t]), battuta \(m.battuta + 1)").accessibilityValue(voce)
        }.frame(height: 44).opacity(muta ? 0.4 : 1)
    }
    private var voce: String { (0..<16).filter { acceso(m.battuta * 16 + $0) }.map { "\($0 + 1)" }.joined(separator: ", ") }
    private func acceso(_ i: Int) -> Bool { t == 4 ? m.colpi.slot[i] >= 0 : m.passo(t, i).acceso }
    private func tocca(_ i: Int) {
        let k = m.battuta * 16 + i
        if t == 4 { m.colpo(k) } else if t == 3 { m.apri(.drum) } else { m.accendi(t, k) }
    }
    private func disegna(_ g: inout GraphicsContext, _ c: Color) {
        let ora = m.stato.suona && m.stato.passo / 16 == m.battuta && m.stato.passo >= 0 ? m.stato.passo % 16 : -1
        for i in 0..<16 {
            let k = m.battuta * 16 + i, x = CGFloat(i) * 33.6 + 1, su = acceso(k), qui = i == ora
            let r = CGRect(x: x + 0.75, y: 0.75, width: 30, height: 42.5)
            g.fill(Path(r), with: .color(c.opacity(qui && su ? 0.45 : i % 4 == 0 ? 0.09 : 0.02)))
            g.stroke(Path(r), with: .color(qui ? .bianco : c.opacity(su ? 0.75 : 0.28)), lineWidth: 1.5)
            guard su else { continue }
            let tinta = qui ? Color.bianco : c
            func riga(_ y: CGFloat, legata: Bool = false) { g.fill(Path(CGRect(x: x + 6, y: y - 1.5, width: legata ? 33.6 : 19.5, height: 3)), with: .color(tinta)) }
            if t == 4 { 
                let s = m.colpi.toni[k]
                g.draw(Text("\(m.colpi.slot[k] + 1)").font(.jura(17)).foregroundStyle(tinta), at: .init(x: x + 15.7, y: s == 0 ? 22 : 16))
                if s != 0 { g.draw(Text(s > 0 ? "+\(s)" : "\(s)").font(.jura(11)).foregroundStyle(tinta), at: .init(x: x + 15.7, y: 34)) }
            }
            else if t == 3 {
                let h = m.passo(3, k).note.map(Tamburo.di)
                for (chi, y) in [("K", 36.0), ("SZC", 26.5), ("LMI", 17), ("HOPRB", 7.5)] where h.contains(where: { chi.contains($0) }) { riga(y) }
            } else {
                let p = m.passo(t, k)
                for n in p.note { riga(CGFloat(37 - 2.2 * Double(min(14, max(0, Scala.grado(t, n).0)))), legata: p.gate == 127 && i < 15) }
            }
        }
    }
}

/// Registra dal vivo su questa linea. Mentre batte i quattro colpi mostra il numero.
struct TastoRec: View {
    let m: Modello, t: Int
    var body: some View {
        let on = m.stato.linea == t, ye = Color.pk
        Button { m.registraLinea(t) } label: {
            ZStack {
                if on { Rectangle().fill(ye) }
                if on && m.stato.attesa { Text(m.stato.conta > 0 ? "\(m.stato.conta)" : "…").font(.jura(18)).foregroundStyle(Color.fondo) }
                else { Circle().fill(on ? Color.fondo : ye).frame(width: 13, height: 13) }
            }.frame(width: 30, height: 30).border(ye.opacity(on ? 1 : 0.5), width: 1.5).frame(maxWidth: .infinity).frame(height: 44)
        }.buttonStyle(Piatto()).accessibilityLabel(on ? "Smetti di registrare \(Modello.nomi[t])" : "Registra \(Modello.nomi[t])").accessibilityAddTraits(on ? .isSelected : [])
    }
}
struct TastoCancella: View {
    let m: Modello, t: Int
    var body: some View {
        let v = m.vuota(t)
        Button { m.cancella(t) } label: {
            Path { p in p.move(to: .init(x: 0, y: 0)); p.addLine(to: .init(x: 12, y: 12)); p.move(to: .init(x: 12, y: 0)); p.addLine(to: .init(x: 0, y: 12)) }
                .stroke(v ? Color.linea : .lilla, lineWidth: 1.8).frame(width: 12, height: 12).frame(maxWidth: .infinity).frame(height: 44)
        }.buttonStyle(Piatto()).disabled(v).accessibilityLabel("Svuota \(Modello.nomi[t])")
    }
}

struct Tastiera: Shape { func path(in r: CGRect) -> Path { Path { p in p.addRect(r.insetBy(dx: 0.5, dy: 0.5)); for i in 1..<4 { let x = r.width * CGFloat(i) / 4; p.move(to: .init(x: x, y: 0)); p.addLine(to: .init(x: x, y: r.height / 2)) } } } }

// MARK: NOTE

struct VistaNote: View {
    let m: Modello
    @State private var tratto: (da: Int, grado: Int, nuova: Bool, a: Int)?
    var body: some View {
        let t = m.traccia, c = Color.tracce[t]
        HStack(spacing: 14) {
            VStack(spacing: 0) {
                ForEach(0..<3, id: \.self) { i in
                    Button { m.strumento(i) } label: {
                        Text(Modello.nomi[i]).font(.jura(15)).tracking(2).foregroundStyle(i == t ? Color.fondo : .tracce[i]).padding(.leading, 12)
                            .frame(maxWidth: .infinity, alignment: .leading).frame(height: 44).background(i == t ? Color.tracce[i] : .clear, ignoresSafeAreaEdges: [])
                    }.buttonStyle(Piatto()).accessibilityAddTraits(i == t ? .isSelected : [])
                }
                Spacer(minLength: 0)
                SceltaSuono(m: m, t: t)
                HStack(spacing: 0) {
                    Freccia(segno: "−", nome: "Ottava sotto") { m.ottave[t] = max(0, m.ottave[t] - 1) }
                    Text("OTTAVA \(m.ottave[t] + 1)").font(.jura(12)).lineLimit(1).minimumScaleFactor(0.8).frame(maxWidth: .infinity)
                    Freccia(segno: "+", nome: "Ottava sopra") { m.ottave[t] = min(3, m.ottave[t] + 1) }
                }
                HStack(spacing: 0) { ForEach(0..<4, id: \.self) { b in Scelta(testo: "\(b + 1)", scelta: m.battuta == b, colore: .bianco, larga: 35) { m.battuta = b } } }
                HStack(spacing: 0) { TastoRec(m: m, t: t).frame(width: 44); Text("REGISTRA").font(.jura(11)).lineLimit(1).fixedSize().foregroundStyle(Color.grigio); TastoCancella(m: m, t: t) }
            }.frame(width: 140)
            HStack(spacing: 0) {
                VStack(spacing: 0) { ForEach((0..<8).reversed(), id: \.self) { r in Text(Scala.nomi[r % 7]).font(.jura(14)).foregroundStyle(r % 7 == 0 ? c : .grigio).frame(maxHeight: .infinity) } }.frame(width: 26)
                Canvas { g, s in disegna(&g, s, t, c) }.contentShape(Rectangle()).gesture(dito(t))
                    .accessibilityElement().accessibilityLabel("Note di \(Modello.nomi[t]), battuta \(m.battuta + 1)")
            }
        }
    }
    private func dito(_ t: Int) -> some Gesture {   // un tocco mette o toglie; trascinando a destra la nota si allunga
        DragGesture(minimumDistance: 0).onChanged { g in
            let i = min(15, max(0, Int(g.location.x / 37.5)))
            if tratto == nil {
                let r = 7 - min(7, max(0, Int(g.startLocation.y / 39.25))), gr = m.ottave[t] * 7 + r, k = m.battuta * 16 + i
                let c = m.passo(t, k).acceso && m.passo(t, k).note.contains { Scala.grado(t, $0).0 == gr }
                if !c { m.nota(t, k, gr) }
                tratto = (k, gr, !c, k)
            } else if let q = tratto, m.battuta * 16 + i > q.da, m.battuta * 16 + i != q.a { m.allunga(t, da: q.da, a: m.battuta * 16 + i); tratto!.a = m.battuta * 16 + i }
        }.onEnded { _ in
            if let q = tratto, !q.nuova, q.a == q.da { m.nota(t, q.da, q.grado) }
            tratto = nil
        }
    }
    private func disegna(_ g: inout GraphicsContext, _ s: CGSize, _ t: Int, _ c: Color) {
        let w = s.width / 16, h = s.height / 8, ora = m.stato.suona && m.stato.passo >= 0 && m.stato.passo / 16 == m.battuta ? m.stato.passo % 16 : -1
        for i in 0..<16 {
            let p = m.passo(t, m.battuta * 16 + i), gradi = p.acceso ? p.note.map { Scala.grado(t, $0) } : []
            for r in 0..<8 {
                let gr = m.ottave[t] * 7 + r, y = CGFloat(7 - r) * h, q = CGRect(x: CGFloat(i) * w + 1.5, y: y + 1.5, width: w - 3, height: h - 3), qui = i == ora
                let su = gradi.first { $0.0 == gr }
                if i % 4 == 0 { g.fill(Path(q), with: .color(Color(0x1B1726))) }
                if let su {
                    var b = q; if !su.1 { b.size.height /= 2 }          // mezza: un semitono sopra la riga
                    if p.gate == 127 && i < 15 { b.size.width += 3 }
                    g.fill(Path(b), with: .color(qui ? .bianco : c))
                }
                g.stroke(Path(q.insetBy(dx: 0.75, dy: 0.75)), with: .color(qui ? .bianco : su != nil ? c : r % 7 == 0 ? .lineaForte : .linea), lineWidth: 1.5)
            }
            // fuori dalle otto righe: un segno sul bordo
            if gradi.contains(where: { $0.0 > m.ottave[t] * 7 + 7 }) { g.fill(Path(CGRect(x: CGFloat(i) * w + 6, y: 0, width: w - 12, height: 3)), with: .color(c)) }
            if gradi.contains(where: { $0.0 < m.ottave[t] * 7 }) { g.fill(Path(CGRect(x: CGFloat(i) * w + 6, y: s.height - 3, width: w - 12, height: 3)), with: .color(c)) }
        }
    }
}

struct SceltaSuono: View {
    let m: Modello, t: Int
    var misura: CGFloat = 12
    var body: some View {
        HStack(spacing: 0) {
            Freccia(segno: "‹", nome: "Suono precedente") { passo(-1) }
            Button { if t < 3 { m.elenco = t } } label: { Text(m.nomeSuono(t)).font(.jura(misura)).lineLimit(1).minimumScaleFactor(0.7).foregroundStyle(Color.tracce[t]).frame(maxWidth: .infinity).frame(height: 44) }.buttonStyle(Piatto())
            Freccia(segno: "›", nome: "Suono successivo") { passo(1) }
        }
    }
    private func passo(_ d: Int) { if t == 3 { m.scegliKit(max(0, m.kit) + d) } else if t == 4 { m.campione((m.slot + d + 8) % 8) } else { m.programma(t, m.stato.prog[t] + d) } }
}

// MARK: DRUM KIT

struct VistaDrum: View {
    let m: Modello
    var body: some View {
        let b = m.batteria
        HStack(alignment: .top, spacing: 18) {
            VStack(alignment: .leading, spacing: 6) {
                Text("SUONO").tracking(2).foregroundStyle(Color.pk)
                ScrollView {
                    LazyVStack(spacing: 0) {
                        ForEach(Kit.tutti.indices, id: \.self) { i in
                            let on = m.kit == i
                            Button { m.scegliKit(i) } label: {
                                VStack(alignment: .leading, spacing: 1) {
                                    Text(Kit.tutti[i].nome).font(.jura(15)).tracking(2)
                                    Text(Kit.tutti[i].testo).font(.jura(11)).foregroundStyle(on ? Color.fondo : .grigio)
                                }.lineLimit(1).padding(.horizontal, 10).frame(maxWidth: .infinity, alignment: .leading).frame(height: 46).foregroundStyle(on ? Color.fondo : .bianco).background(on ? Color.pk : .clear, ignoresSafeAreaEdges: [])
                            }.buttonStyle(Piatto()).accessibilityAddTraits(on ? .isSelected : [])
                        }
                    }
                }.scrollIndicators(.hidden)
            }.frame(width: 150)
            VStack(alignment: .leading, spacing: 6) {
                Text("RITMO").tracking(2).foregroundStyle(Color.cy)
                ScrollViewReader { sc in
                    ScrollView {
                        LazyVStack(alignment: .leading, spacing: 0) {
                            ForEach(Ritmo.tutti.indices, id: \.self) { i in
                                if i == 0 || Ritmo.tutti[i - 1].famiglia != Ritmo.tutti[i].famiglia { Text(Ritmo.tutti[i].famiglia).font(.jura(11)).tracking(2).foregroundStyle(Color.grigio).padding(.leading, 10).frame(height: 26, alignment: .bottom) }
                                RigaRitmo(r: Ritmo.tutti[i], on: b?.ritmo == i) { m.scegliRitmo(i) }.id(i)
                            }
                        }
                    }.scrollIndicators(.hidden).onAppear { if let b { sc.scrollTo(b.ritmo, anchor: .center) } }
                }
            }.frame(width: 226)
            VStack(alignment: .leading, spacing: 0) {
                (Text(m.nomeKit).foregroundStyle(Color.pk) + Text(" + ").foregroundStyle(Color.grigio) + Text(b.map { Ritmo.tutti[$0.ritmo].nome } ?? "A mano").foregroundStyle(Color.cy))
                    .font(.jura(24, leggero: true)).lineLimit(1).minimumScaleFactor(0.6).frame(height: 28)
                Spacer(minLength: 0)
                ForEach(0..<5, id: \.self) { j in RigaCorsia(m: m, j: j, spenta: b?.spente.contains(j) ?? false) }
                Spacer(minLength: 0)
                fila("DENSITÀ", [("ESSENZIALE", 0), ("NORMALE", 1), ("PIENO", 2)], b?.densita, .ye) { v in m.cambia { $0.densita = v } }
                Spacer(minLength: 0)
                fila("STACCO", [("MAI", 0), ("OGNI 2", 2), ("OGNI 4", 4)], b?.stacco, .vi) { v in m.cambia { $0.stacco = v } }
            }.frame(maxWidth: .infinity)
        }
    }
    private func fila(_ n: String, _ v: [(String, Int)], _ s: Int?, _ c: Color, _ f: @escaping (Int) -> Void) -> some View {
        HStack(spacing: 0) {
            Text(n).font(.jura(12)).foregroundStyle(Color.grigio).frame(width: 74, alignment: .leading)
            ForEach(v, id: \.1) { q in Scelta(testo: q.0, scelta: s == q.1, colore: c, misura: 13, larga: nil) { f(q.1) } }
        }
    }
}

struct RigaRitmo: View {
    let r: Ritmo, on: Bool, fai: () -> Void
    var body: some View {
        Button(action: fai) {
            VStack(spacing: 5) {
                HStack { Text(r.nome); Spacer(); Text("\(r.bpm)").foregroundStyle(on ? Color.fondo : .grigio) }.font(.jura(14)).lineLimit(1)
                Canvas { g, _ in
                    for (chi, y, c) in [("HOP", 0.0, Color.cy), ("SZCRB", 4, .bianco), ("KLMI", 8, .pk)] {
                        for i in 0..<16 where chi.contains(where: { r.colpi[$0]?.contains(Character(String(i, radix: 16))) == true }) {
                            g.fill(Path(CGRect(x: Double(i) * 12.7 + 1, y: y, width: 8, height: 3)), with: .color(on ? .fondo : c))
                        }
                    }
                }.frame(width: 204, height: 11)
            }.padding(.horizontal, 10).frame(height: 46).foregroundStyle(on ? Color.fondo : .bianco).background(on ? Color.cy : .clear, ignoresSafeAreaEdges: [])
        }.buttonStyle(Piatto()).accessibilityLabel("\(r.nome), \(r.bpm)").accessibilityAddTraits(on ? .isSelected : [])
    }
}

struct RigaCorsia: View {
    let m: Modello, j: Int, spenta: Bool
    var body: some View {
        let c = Color.corsie[j]
        Button { m.cambia { if $0.spente.contains(j) { $0.spente.remove(j) } else { $0.spente.insert(j) } } } label: {
            HStack(spacing: 0) {
                Text(Corsia.tutte[j].nome).font(.jura(12)).frame(width: 74, alignment: .leading)
                Canvas { g, _ in
                    let ora = m.stato.suona && m.stato.passo >= 0 && m.stato.passo / 16 == m.battuta ? m.stato.passo % 16 : -1
                    for i in 0..<16 {
                        let r = CGRect(x: CGFloat(i) * 16.4 + CGFloat(i / 4) * 2, y: 2, width: 14, height: 22), p = m.passo(3, m.battuta * 16 + i)
                        if p.acceso && p.note.contains(where: { Corsia.di(Tamburo.di($0)) == j }) { g.fill(Path(r), with: .color(i == ora ? .bianco : c.opacity(0.55))) }
                        g.stroke(Path(r.insetBy(dx: 0.5, dy: 0.5)), with: .color(c.opacity(0.3)), lineWidth: 1)
                    }
                }.frame(width: 270, height: 26)
            }.frame(height: 32).foregroundStyle(c).opacity(spenta ? 0.35 : 1)
        }.buttonStyle(Piatto()).accessibilityLabel(Corsia.tutte[j].nome).accessibilityValue(spenta ? "spenta" : "accesa")
    }
}

// MARK: SAMPLER

struct VistaSampler: View {
    @Bindable var m: Modello
    @State private var giu: Set<Int> = []
    var body: some View {
        let c = m.campioni[m.slot]
        HStack(spacing: 24) {
            LazyVGrid(columns: [GridItem(.flexible(), spacing: 8), GridItem(.flexible())], spacing: 8) {
                ForEach(0..<8, id: \.self) { i in
                    let on = m.slot == i, p = m.campioni[i].pieno
                    VStack(spacing: 3) { Text("\(i + 1)").font(.jura(20)); Text(p ? m.campioni[i].nome : "vuoto").font(.jura(11)).lineLimit(1) }
                        .foregroundStyle(on ? Color.fondo : p ? .or : .grigio).frame(maxWidth: .infinity).frame(height: 72)
                        .background(on ? Color.or : giu.contains(i) ? Color.or.opacity(0.4) : .clear, ignoresSafeAreaEdges: []).border(p || on ? Color.or : .lineaForte, width: 1.5)
                        .accessibilityElement(children: .combine).accessibilityAddTraits(.isButton).accessibilityAction { m.suonaCampione(i) }
                }
            }.overlay(Dita(colonne: 2, righe: 4, spazio: 8, giu: { giu.insert($0); m.suonaCampione($0) }, su: { giu.remove($0) }).accessibilityHidden(true)).frame(width: 200)
            VStack(spacing: 0) {
                HStack(alignment: .firstTextBaseline) {
                    Text(c.pieno ? c.nome : "Campione \(m.slot + 1) vuoto").font(.jura(24, leggero: true)).foregroundStyle(Color.or)
                    Spacer()
                    Text(info(c)).foregroundStyle(Color.lilla).monospacedDigit()
                }.frame(height: 28)
                Spacer(minLength: 0)
                Canvas { g, s in onda(&g, s, c) }.frame(width: 532, height: 74).accessibilityLabel("Forma d'onda")
                Spacer(minLength: 0)
                HStack(spacing: 12) {                   // come si suona
                    Tastiera().stroke(Color.or, lineWidth: 1.5).frame(width: 30, height: 20)
                    Text(guida(c)).font(.jura(13)).foregroundStyle(Color.bianco).lineSpacing(1).frame(maxWidth: .infinity, alignment: .leading)
                    if c.pieno { Text("REGISTRA NEL SEQ").font(.jura(11)).lineLimit(1).fixedSize().foregroundStyle(Color.grigio); TastoRec(m: m, t: 4).frame(width: 44) }
                }.frame(height: 44)
                Spacer(minLength: 0)
                HStack(spacing: 16) {
                    Manopola(nome: "INIZIO", colore: c.pieno ? .bianco : .grigio, valore: c.a, da: 0, a: 99, testo: "\(c.a)", misura: 38) { v in m.regolaCampione { $0.a = min(v, $0.b - 1) } }
                    Manopola(nome: "FINE", colore: c.pieno ? .bianco : .grigio, valore: c.b, da: 1, a: 100, testo: "\(c.b)", misura: 38) { v in m.regolaCampione { $0.b = max(v, $0.a + 1) } }
                    Manopola(nome: "PITCH", colore: c.pieno ? .cy : .grigio, valore: c.pitch, da: -12, a: 12, testo: c.pitch > 0 ? "+\(c.pitch)" : "\(c.pitch)", misura: 38) { v in m.regolaCampione { $0.pitch = v } }
                    Manopola(nome: "VOLUME", colore: c.pieno ? .ye : .grigio, valore: c.vol, da: 0, a: 127, testo: "\(c.vol)", misura: 38) { v in m.regolaCampione { $0.vol = v } }
                }
                Spacer(minLength: 0)
                HStack(spacing: 10) {
                    tasto(m.registra ? "FERMA" : "REGISTRA", .or, m.registra, 170, m.tastoRegistra)
                    tasto(m.fonte == .microfono ? "DAL MICROFONO" : "DALL'FM-1", .bianco, false, 130) { m.fonte = m.fonte == .microfono ? .fm1 : .microfono }.disabled(m.registra)
                    tasto("AL CONTRARIO", .vi, c.rev, 128) { m.regolaCampione { $0.rev.toggle() } }
                    tasto("SVUOTA", .lilla, false, 74, m.svuota).disabled(!c.pieno)
                }
            }.frame(width: 532)
        }
    }
    private func guida(_ c: Campione) -> String {
        if m.registra { return "Canta o suona vicino al telefono. Poi premi FERMA." }
        if m.stato.linea == 4 { return m.stato.attesa ? "Quattro colpi, poi suona i tasti dell'FM-1." : "Suona i tasti dell'FM-1: sto scrivendo nel sequencer." }
        return c.pieno ? "Suonalo con i tasti dell'FM-1: il Do lo fa sentire com'è, gli altri lo intonano." : "Premi REGISTRA e canta qualcosa. Poi lo suoni con i tasti dell'FM-1."
    }
    private func info(_ c: Campione) -> String {
        func s(_ x: Double) -> String { String(format: "%.1f", x).replacingOccurrences(of: ".", with: ",") }
        if m.registra { return s(m.secondi) + " s" }
        if let i = m.invio { return "INVIO \(Int(i * 100))%" }
        return (c.pieno ? s(c.suonati) + " s   " : "") + "LIBERI " + s(max(0, m.memoria)) + " s"
    }
    private func tasto(_ n: String, _ c: Color, _ on: Bool, _ w: CGFloat, _ f: @escaping () -> Void) -> some View {
        Button(action: f) { Text(n).font(.jura(13)).tracking(1).lineLimit(1).foregroundStyle(on ? Color.fondo : c).frame(width: w, height: 48).background(on ? c : .clear, ignoresSafeAreaEdges: []).border(c, width: 1.5) }.buttonStyle(Piatto())
    }
    private func onda(_ g: inout GraphicsContext, _ s: CGSize, _ c: Campione) {
        let mezzo = s.height / 2
        g.fill(Path(CGRect(x: 0, y: mezzo - 0.5, width: s.width, height: 1)), with: .color(.linea))
        if m.registra {
            for (i, p) in m.livello.enumerated() { let h = max(1, CGFloat(min(1, p * 2.5)) * mezzo); g.fill(Path(CGRect(x: CGFloat(i) * 4, y: mezzo - h, width: 2, height: h * 2)), with: .color(.or)) }
            return
        }
        guard c.pieno, !m.onde[m.slot].isEmpty else { return }
        let o = c.rev ? m.onde[m.slot].reversed() : m.onde[m.slot], da = c.rev ? 100 - c.b : c.a, a = c.rev ? 100 - c.a : c.b
        for (i, p) in o.enumerated() {
            let x = CGFloat(i) * s.width / CGFloat(o.count), pc = i * 100 / o.count, h = max(1, CGFloat(p) / 127 * mezzo)
            g.fill(Path(CGRect(x: x, y: mezzo - h, width: 2, height: h * 2)), with: .color(pc >= da && pc < a ? .or : Color(0x6B6485)))
        }
        for q in [da, a] { g.fill(Path(CGRect(x: CGFloat(q) / 100 * (s.width - 2), y: 0, width: 2, height: s.height)), with: .color(.bianco)) }
    }
}

// MARK: PAD

struct VistaPad: View {
    let m: Modello
    @State private var giu: Set<Int> = []
    var body: some View {
        let t = m.sorgente, c = Color.tracce[t], righe = t == 4 ? 2 : 3
        HStack(spacing: 24) {
            VStack(spacing: 6) {
            HStack(spacing: 10) {                       // in due: il telefono e l'FM-1, ognuno il suo strumento
                (Text("Tocca i pad: suoni ").foregroundStyle(Color.lilla) + Text(Modello.nomi[t]).foregroundStyle(c)
                    + Text(m.stato.tasti == t ? ", lo stesso dei tasti dell'FM-1." : ". Intanto con i tasti dell'FM-1 suoni ").foregroundStyle(Color.lilla)
                    + Text(m.stato.tasti == t ? "" : Modello.nomi[m.stato.tasti]).foregroundStyle(Color.tracce[m.stato.tasti])).font(.jura(13)).lineLimit(1).minimumScaleFactor(0.7).frame(maxWidth: .infinity, alignment: .leading)
                TastoRec(m: m, t: t).frame(width: 44)
            }.frame(height: 36)
            VStack(spacing: 8) {
                ForEach(0..<righe, id: \.self) { r in
                    HStack(spacing: 8) {
                        ForEach(0..<4, id: \.self) { k in
                            let i = r * 4 + k, col = colore(i), g = giu.contains(i)
                            ZStack(alignment: .bottom) {
                                Barre(alta: g ? 1 : 0).fill(col.opacity(0.7)).padding(3).animation(g ? nil : .easeOut(duration: 0.28), value: g)
                                Text(nome(i)).font(.jura(15)).tracking(1).lineLimit(1).foregroundStyle(g ? Color.fondo : col).frame(maxWidth: .infinity, maxHeight: .infinity)
                            }.border(col, width: 1.5)
                                .accessibilityElement(children: .combine).accessibilityAddTraits(.isButton).accessibilityAction { premi(i); lascia(i) }
                        }
                    }
                }
            }.overlay(Dita(colonne: 4, righe: righe, spazio: 8, giu: premi, su: lascia).id(t).accessibilityHidden(true))
            }.frame(width: 516)
            VStack(spacing: 0) {
                HStack(spacing: 0) {
                    Freccia(segno: "‹", nome: "Traccia precedente") { m.sorgente = (t + 4) % 5 }
                    Text(Modello.nomi[t]).font(.jura(20)).tracking(2).lineLimit(1).minimumScaleFactor(0.7).foregroundStyle(c).frame(maxWidth: .infinity)
                    Freccia(segno: "›", nome: "Traccia successiva") { m.sorgente = (t + 1) % 5 }
                }
                SceltaSuono(m: m, t: t, misura: 14)
                if t < 3 {
                    HStack(spacing: 0) {
                        Freccia(segno: "−", nome: "Ottava sotto") { m.ottave[t] = max(0, m.ottave[t] - 1) }
                        Text("OTTAVA \(m.ottave[t] + 1)").font(.jura(12)).lineLimit(1).minimumScaleFactor(0.8).frame(maxWidth: .infinity)
                        Freccia(segno: "+", nome: "Ottava sopra") { m.ottave[t] = min(3, m.ottave[t] + 1) }
                    }
                }
                Spacer(minLength: 0)
                if t == 4 { Text(m.campioni[m.slot].pieno ? "Un pad per ogni campione. Con i tasti dell'FM-1 suoni quello scelto, intonato." : "Registra un campione in SAMPLER.").font(.jura(13)).foregroundStyle(Color.lilla).multilineTextAlignment(.center) }
                else {
                    LazyVGrid(columns: [GridItem(.flexible(), spacing: 12), GridItem(.flexible())], spacing: 18) {
                        ForEach(manopole, id: \.0) { q in
                            let v = m.valore(t, q.1), st = Int((Double(v - 64) / 64 * 12).rounded())
                            Manopola(nome: q.0, colore: q.2, valore: v, da: 0, a: 127, testo: q.1 == .fine ? (st > 0 ? "+\(st)" : "\(st)") : "\(v)", misura: 40) { m.regola(t, q.1, $0) }
                        }
                    }
                }
                Spacer(minLength: 0)
            }
        }.onChange(of: t) { giu = [] }
    }
    private var manopole: [(String, Param, Color)] {
        m.sorgente == 3 ? [("TUNE", .fine, .pk), ("DECAY", .ampDecay, .cy), ("NOISE", .noise, .vi), ("CUTOFF", .cutoff, .ye)]
            : [("CUTOFF", .cutoff, .pk), ("RESO", .reso, .cy), ("ATTACK", .ampAttack, .vi), ("RELEASE", .ampRelease, .ye)]
    }
    private func grado(_ i: Int) -> Int { (2 - i / 4) * 4 + i % 4 }            // la fila bassa è la più grave
    private func midi(_ i: Int) -> UInt8 { Scala.midi(m.sorgente, grado(i) + m.ottave[m.sorgente] * 7) }
    private func nome(_ i: Int) -> String {
        switch m.sorgente {
        case 3: return Tamburo.tutti[i].nome
        case 4: return m.campioni[i].pieno ? m.campioni[i].nome : "\(i + 1)"
        default: return Scala.nomi[grado(i) % 7] + "\(m.ottave[m.sorgente] + grado(i) / 7 + 1)"
        }
    }
    private func colore(_ i: Int) -> Color {
        switch m.sorgente {
        case 3: return .corsie[Corsia.di(Tamburo.tutti[i].id)]
        case 4: return m.campioni[i].pieno ? .or : Color(0x6B6485)
        default: return grado(i) % 7 == 0 ? .bianco : .tracce[m.sorgente]
        }
    }
    @MainActor private final class Tenute { var n: [Int: (Int, UInt8)] = [:] }
    @State private var tenute = Tenute()        // (cosa suona ogni pad: l'ottava può cambiare con il dito giù)
    private func premi(_ i: Int) {
        giu.insert(i)
        switch m.sorgente {
        case 4: m.suonaCampione(i)
        case 3: tenute.n[i] = (3, Tamburo.tutti[i].nota); m.giu(3, Tamburo.tutti[i].nota, vel: 112)
        default: let n = midi(i); tenute.n[i] = (m.sorgente, n); m.giu(m.sorgente, n)
        }
    }
    private func lascia(_ i: Int) { giu.remove(i); if let q = tenute.n.removeValue(forKey: i) { m.su(q.0, q.1) } }
}

struct Barre: Shape {               // il quadrato piatto che si riempie a strisce, dal basso
    var alta: Double
    var animatableData: Double { get { alta } set { alta = newValue } }
    func path(in r: CGRect) -> Path { Path { p in var y = r.maxY; while y > r.maxY - r.height * alta { p.addRect(CGRect(x: r.minX, y: max(r.minY, y - 4), width: r.width, height: min(4, y - r.minY))); y -= 6 } } }
}

// MARK: MIXER

struct VistaMixer: View {
    let m: Modello
    var body: some View { HStack(spacing: 14) { ForEach(0..<5, id: \.self) { t in Canale(m: m, t: t) } } }
}

struct Canale: View {               // il volume si trascina su e giù; dentro, a strisce, quanto suona
    let m: Modello, t: Int
    @State private var partenza: Int?
    var body: some View {
        let c = Color.tracce[t], muta = m.stato.muti >> t & 1 == 1, v = m.volume(t), mia = m.stato.tasti == t
        VStack(spacing: 8) {
            Button { m.tasti(t) } label: {
                HStack(spacing: 6) { Text(Modello.nomi[t]).font(.jura(14)).tracking(1.5); if mia { Tastiera().stroke(Color.fondo, lineWidth: 1).frame(width: 16, height: 10) } }
                    .lineLimit(1).foregroundStyle(mia ? Color.fondo : c).frame(maxWidth: .infinity).frame(height: 36).background(mia ? c : .clear, ignoresSafeAreaEdges: [])
            }.buttonStyle(Piatto()).accessibilityHint("La suonano i tasti dell'FM-1")
            GeometryReader { g in
                let h = g.size.height, y = h * (1 - CGFloat(v) / 127)
                ZStack(alignment: .top) {
                    Rectangle().fill(c.opacity(0.10)).frame(height: h - y).offset(y: y)
                    Barre(alta: m.stato.suona || m.stato.picchi[t] > 0 ? Double(m.stato.picchi[t]) / 127 : 0).fill(c.opacity(0.75)).frame(width: 34).animation(.linear(duration: 0.09), value: m.stato.picchi[t])
                    Rectangle().fill(Color.lineaForte).frame(width: 14, height: 1.5).frame(maxWidth: .infinity, alignment: .trailing).offset(y: h * (1 - 100.0 / 127))      // 100: com'è
                    Rectangle().fill(Color.bianco).frame(height: 4).offset(y: min(h - 4, max(0, y - 2)))
                    Text("\(v)").font(.jura(26, leggero: true)).monospacedDigit().foregroundStyle(Color.bianco).padding(.leading, 8).frame(maxWidth: .infinity, alignment: .leading).offset(y: y > h - 40 ? y - 36 : y + 6)
                }.frame(width: g.size.width, height: h, alignment: .top).border(c.opacity(0.6), width: 1.5).contentShape(Rectangle())
                    .gesture(DragGesture(minimumDistance: 2).onChanged { q in
                        let p = partenza ?? v; partenza = p
                        m.volume(t, p - Int((q.translation.height / h * 127).rounded()))
                    }.onEnded { _ in partenza = nil })
                    .simultaneousGesture(TapGesture(count: 2).onEnded { m.volume(t, 100) })
            }
            .accessibilityElement().accessibilityLabel("Volume \(Modello.nomi[t])").accessibilityValue("\(v)").accessibilityAdjustableAction { m.volume(t, v + ($0 == .increment ? 6 : -6)) }
            Button { m.muto(t) } label: {
                Text("MUTO").font(.jura(13)).tracking(2).foregroundStyle(muta ? Color.fondo : c).frame(maxWidth: .infinity).frame(height: 44).background(muta ? c : .clear, ignoresSafeAreaEdges: []).border(c, width: 1.5)
            }.buttonStyle(Piatto()).accessibilityAddTraits(muta ? .isSelected : [])
        }.opacity(muta ? 0.5 : 1)
    }
}
