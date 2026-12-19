# OberVave ITALO

Fork personale di [OberVave](https://github.com/zvenson/obervave) (GPL-3.0) per l'M-VAVE FM-1, orientato al suono
italo e noir-synth. Per ora gira nel simulatore; non è ancora stato provato sullo strumento.

## Cosa aggiunge

- **Filtro TRAVEL** (FILTER → TYPE): passa basso e passa alto da 12 dB in serie, il passa alto non supera mai il passa
  basso. CUTOFF muove il passa basso, MORPH il passa alto.
- **ENSEMBLE** (FX → CHORUS, manopola 4): tre linee di ritardo modulate da un LFO lento e da uno veloce, come gli
  ensemble delle string machine.
- **PARA** (VOICE → MODE): una voce sola per tutti i tasti, un filtro e un inviluppo comuni; ogni tasto ha il suo
  attacco e il suo rilascio.
- **DRUM** (VOICE → MODE): batteria sintetizzata, uno strumento per nota (C cassa, C# rim, D rullante, D# clap,
  E rullante 2, F/G/A tom, F#/G#/A# charleston chiuso/pedale/aperto, B campanaccio). FINE accorda, DECAY allunga,
  CUTOFF colora, NOISE dà lo schiocco, DRIVE satura, SPREAD apre lo stereo.
- **BENDER +** (EDIT, settima pagina): BENDER, REPEAT, TV RATE / TV DEPTH (vibrato del filtro).
- **Onde CHO I e CHO II** (OSC 1, OSC 2): impulsi con modulazione di larghezza interna, lenta e profonda / più veloce.
- **Banco 1-16** e **pattern 1** dimostrativo (Am F C G, 120 BPM, quattro tracce).

## Prestazioni (simulatore, misure relative)

- I 16 programmi nuovi con 8 tasti costano meno del programma più pesante di OberVave originale.
- La demo a quattro tracce con effetti costa circa metà del programma più pesante dell'originale.
- RAM in più rispetto all'originale: circa 1,3 KB (le coppie di oscillatori di PARA).

## Comandi

    sh tests/run_host.sh SCRIPT.txt          # build per computer, WAV in build/host
    python3 tests/italo_check.py             # i controlli del fork (demo, batteria, PARA, TRAVEL)
    ZIG="python3 -m ziglang" sh web/sim/build.sh && node tests/sim_test.mjs   # simulatore
    python3 tools/pack_single.py ITALO-simulatore.html                       # simulatore in un file solo

Per l'FM-1 serve la build ufficiale (`./build.sh`: toolchain JieLi e SDK AC79) e una prova sullo strumento.
