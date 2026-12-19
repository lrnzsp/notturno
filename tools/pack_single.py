#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# (ITALO) docs/sim/* -> one HTML that opens by double-click (file://): the CSS, the logo, the wasm and the worklet inside.
# The worklet goes in as a data: URL (a blob: one is refused on file://).   python3 tools/pack_single.py [OUT.html]
import base64, json, sys, pathlib
d = pathlib.Path(__file__).resolve().parent.parent / "docs" / "sim"
out = sys.argv[1] if len(sys.argv) > 1 else "NOTTURNO-simulatore.html"
html, css, js, wk = ((d / f).read_text() for f in ("index.html", "sim.css", "sim.js", "worklet.js"))
logo = "data:image/png;base64," + base64.b64encode((d / "logo.png").read_bytes()).decode()
wasm = base64.b64encode((d / "obervave.wasm").read_bytes()).decode()
old = """const [wasm] = await Promise.all([fetch('obervave.wasm').then((r) => { if (!r.ok) throw new Error('obervave.wasm: ' + r.status); return r.arrayBuffer(); }),
        S.ctx.audioWorklet.addModule('worklet.js')]);"""
new = """const [wasm] = await Promise.all([Promise.resolve(Uint8Array.from(atob(window.__ITALO_WASM), (c) => c.charCodeAt(0)).buffer),
        S.ctx.audioWorklet.addModule('data:text/javascript;base64,' + btoa(unescape(encodeURIComponent(window.__ITALO_WORKLET))))]);"""
assert js.count(old) == 1
js = js.replace(old, new)
html = html.replace('<link rel="stylesheet" href="sim.css">', "<style>\n" + css + "\n</style>")
html = html.replace('href="logo.png"', 'href="' + logo + '"').replace('src="logo.png"', 'src="' + logo + '"')
payload = '<script>\nwindow.__ITALO_WASM = "' + wasm + '";\nwindow.__ITALO_WORKLET = ' + json.dumps(wk) + ";\n</script>\n"
html = html.replace('<script src="sim.js"></script>', payload + "<script>\n" + js + "\n</script>")
pathlib.Path(out).write_text(html)
print(out, len(html), "B")
