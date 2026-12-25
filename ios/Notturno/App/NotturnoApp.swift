// SPDX-License-Identifier: GPL-3.0-only
// NOTTURNO per iPhone: sequencer, batteria e campionatore dell'FM-1 via USB. Il suono esce sempre dall'FM-1.
import SwiftUI

@main struct NotturnoApp: App {
    @State private var m = Modello()
    @Environment(\.scenePhase) private var fase
    var body: some Scene {
        WindowGroup {
            Schermo(m: m).preferredColorScheme(.dark).statusBarHidden().persistentSystemOverlays(.hidden)
                .onChange(of: fase, initial: true) { _, f in
                    if f == .active { m.attiva(); UIApplication.shared.isIdleTimerDisabled = true } else if f == .background { m.pausa() }
                }
        }
    }
}

/// Il disegno è di 756 x 368 punti: si adatta allo schermo intero, fuori dalla tacca.
struct Schermo: View {
    @Bindable var m: Modello
    var body: some View {
        GeometryReader { g in
            let k = min(g.size.width / 756, (g.size.height + g.safeAreaInsets.top + g.safeAreaInsets.bottom) / 390)
            VStack(spacing: 10) {
                Testata(m: m)
                Group {
                    switch m.vista {
                    case .seq: VistaSeq(m: m)
                    case .note: VistaNote(m: m)
                    case .drum: VistaDrum(m: m)
                    case .smp: VistaSampler(m: m)
                    case .pad: VistaPad(m: m)
                    case .mixer: VistaMixer(m: m)
                    }
                }.frame(maxHeight: .infinity)
            }
            .frame(width: 756, height: 368)
            .overlay { if let t = m.elenco { Elenco(m: m, t: t) } }
            .overlay { if m.presenza != .pronto && !m.senzaFM1 { Attacca(m: m) } else if m.presenza == .pronto && !m.pronto { Velo { Text("LEGGO L'FM-1").font(.jura(24, leggero: true)) } } }
            .scaleEffect(k)
            .position(x: g.size.width / 2, y: (g.size.height + g.safeAreaInsets.bottom - g.safeAreaInsets.top) / 2)
        }
        .foregroundStyle(Color.bianco).font(.jura(13)).background(Color.fondo.ignoresSafeArea())
        .task(id: m.messaggio) {
            guard !m.messaggio.isEmpty else { return }
            try? await Task.sleep(for: .seconds(4)); if !Task.isCancelled { m.messaggio = "" }
        }
        .task(id: m.presenza) { while !Task.isCancelled && m.presenza != .pronto { try? await Task.sleep(for: .seconds(2)); m.attiva() } }
    }
}

struct Velo<C: View>: View {
    @ViewBuilder let dentro: C
    var body: some View { ZStack { Color.fondo; dentro }.frame(width: 900, height: 460).contentShape(Rectangle()) }
}

struct Attacca: View {
    let m: Modello
    var body: some View {
        Velo {
            VStack(spacing: 14) {
                Palla(colore: .cy, giro: 0, raggio: 34).frame(width: 120, height: 120)
                Text(m.presenza == .muto ? "QUESTO FM-1 NON RISPONDE" : "COLLEGA L'FM-1").font(.jura(30, leggero: true))
                Text(m.presenza == .muto ? "Serve NOTTURNO con il collegamento all'iPhone: aggiorna il firmware." : "Con il cavo USB. Il suono esce dall'FM-1.").font(.jura(14)).foregroundStyle(Color.lilla)
                Button(action: m.senza) { Text("GUARDA SENZA FM-1").font(.jura(13)).tracking(1.5).foregroundStyle(Color.vi).frame(height: 44).padding(.horizontal, 20) }.buttonStyle(Piatto())
            }
        }
    }
}

struct Testata: View {
    let m: Modello
    var body: some View {
        HStack(spacing: 0) {
            Button(action: m.suona) {
                Group { if m.stato.suona { Rectangle().frame(width: 14, height: 14) } else { Triangolo().frame(width: 14, height: 16) } }
                    .foregroundStyle(m.stato.suona ? Color.fondo : .pk).frame(width: 52, height: 44)
                    .background(m.stato.suona ? Color.pk : .clear, ignoresSafeAreaEdges: []).border(Color.pk, width: 1.5)
            }.buttonStyle(Piatto()).accessibilityLabel(m.stato.suona ? "Ferma" : "Suona")
            Freccia(segno: "−", nome: "Rallenta") { m.tempo(-1) }.padding(.leading, 8)
            Text("\(m.stato.tempo)").font(.jura(28, leggero: true)).monospacedDigit().foregroundStyle(Color.ye).frame(width: 54)
            Freccia(segno: "+", nome: "Accelera") { m.tempo(1) }
            Spacer(minLength: 0)
            ForEach(Vista.allCases, id: \.self) { v in
                Button { m.apri(v) } label: {
                    Text(v.rawValue).tracking(1.5).foregroundStyle(m.vista == v ? Color.bianco : .grigio).padding(.horizontal, 10).frame(height: 44)
                        .overlay(alignment: .bottom) { if m.vista == v { Rectangle().fill(Color.bianco).frame(height: 2) } }
                }.buttonStyle(Piatto()).accessibilityAddTraits(m.vista == v ? .isSelected : [])
            }
            Spacer(minLength: 0)
            Button(action: m.tastiFM1) {
                VStack(alignment: .trailing, spacing: 2) {
                    Text("TASTI FM-1").font(.jura(11)).foregroundStyle(Color.lilla)
                    Text(Modello.nomi[m.stato.tasti] + " ›").font(.jura(14)).foregroundStyle(Color.tracce[m.stato.tasti])
                }.frame(width: 104, height: 44, alignment: .trailing)
            }.buttonStyle(Piatto()).accessibilityLabel("I tasti dell'FM-1 suonano \(Modello.nomi[m.stato.tasti]), cambia")
        }.frame(height: 44)
        .overlay(alignment: .bottom) {
            if !m.messaggio.isEmpty {
                Text(m.messaggio).font(.jura(13)).tracking(1).foregroundStyle(Color.fondo).padding(.horizontal, 14).frame(height: 30).background(Color.ye, ignoresSafeAreaEdges: []).offset(y: 34).allowsHitTesting(false)
            }
        }
        .overlay(alignment: .bottom) {
            if let t = m.cancellata, m.messaggio.isEmpty {
                Button(action: m.ripristina) {
                    (Text("\(Modello.nomi[t]) SVUOTATO   ").foregroundStyle(Color.lilla) + Text("ANNULLA").foregroundStyle(Color.ye)).font(.jura(14)).tracking(1)
                        .padding(.horizontal, 18).frame(height: 36).background(Color(0x1B1726), ignoresSafeAreaEdges: []).border(Color.ye, width: 1.5)
                }.buttonStyle(Piatto()).offset(y: 40)
                    .task(id: t) { try? await Task.sleep(for: .seconds(7)); if !Task.isCancelled { m.dimenticaCopia() } }
            }
        }.zIndex(2)
    }
}

struct Triangolo: Shape { func path(in r: CGRect) -> Path { Path { p in p.move(to: r.origin); p.addLine(to: CGPoint(x: r.maxX, y: r.midY)); p.addLine(to: CGPoint(x: r.minX, y: r.maxY)); p.closeSubpath() } } }

/// La palla da discoteca di NOTTURNO.
struct Palla: View {
    let colore: Color, giro: Double, raggio: CGFloat
    var luce = 0.8
    var body: some View {
        Canvas { c, s in
            c.translateBy(x: s.width / 2, y: s.height / 2); let r = raggio
            var raggi = Path(), diag = Path()
            for i in 0..<4 {
                let a = giro * 0.4 + Double(i) * .pi / 2, b = a + .pi / 4
                raggi.move(to: .init(x: cos(a) * r * 1.33, y: sin(a) * r * 1.33)); raggi.addLine(to: .init(x: cos(a) * r * 1.8, y: sin(a) * r * 1.8))
                diag.move(to: .init(x: cos(b) * r * 1.33, y: sin(b) * r * 1.33)); diag.addLine(to: .init(x: cos(b) * r * 1.6, y: sin(b) * r * 1.6))
            }
            c.stroke(raggi, with: .color(.pk.opacity(luce)), lineWidth: 1.5); c.stroke(diag, with: .color(.ye.opacity(luce)), lineWidth: 1.2)
            func ell(_ y: CGFloat, _ rx: CGFloat, _ ry: CGFloat) -> Path { Path(ellipseIn: CGRect(x: -rx, y: y - ry, width: rx * 2, height: ry * 2)) }
            c.fill(ell(0, r, r), with: .color(.fondo)); c.stroke(ell(0, r, r), with: .color(colore), lineWidth: 1.6)
            for y in [-0.5, 0, 0.5] { c.stroke(ell(r * y, r * sqrt(1 - y * y), r * 0.22), with: .color(colore.opacity(0.7)), lineWidth: 1) }
            c.stroke(ell(0, abs(cos(giro)) * r * 0.86, r), with: .color(colore.opacity(0.7)), lineWidth: 1)
        }.accessibilityHidden(true)
    }
}

struct Elenco: View {               // la scelta del suono di una traccia
    let m: Modello, t: Int
    var body: some View {
        VStack(spacing: 8) {
            HStack {
                Text("SUONO DI \(Modello.nomi[t])").font(.jura(20, leggero: true)).foregroundStyle(Color.tracce[t]); Spacer()
                Button { m.elenco = nil } label: { Text("CHIUDI").tracking(1.5).frame(width: 90, height: 44, alignment: .trailing) }.buttonStyle(Piatto())
            }
            ScrollView {
                LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 6), count: 5), spacing: 4) {
                    ForEach(m.programmi.indices.filter { $0 != Proto.progDrum && !($0 > 63 && m.programmi[$0] == "INIT") }, id: \.self) { i in
                        let on = m.stato.prog[t] == i
                        Button { m.programma(t, i) } label: {
                            Text(m.programmi[i].isEmpty ? "\(i + 1)" : m.programmi[i]).font(.jura(13)).lineLimit(1).frame(maxWidth: .infinity).frame(height: 44)
                                .foregroundStyle(on ? Color.fondo : .bianco).background(on ? Color.tracce[t] : Color(0x14111E), ignoresSafeAreaEdges: [])
                        }.buttonStyle(Piatto())
                    }
                }
            }.scrollIndicators(.hidden)
        }.padding(.vertical, 4).frame(width: 756, height: 368).background(Color.fondo.frame(width: 900, height: 460))
    }
}
