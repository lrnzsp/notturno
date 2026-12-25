#!/bin/bash
# Costruisce l'app NOTTURNO quando compare il file "costruisci" (al massimo per 90 minuti), fa le foto dal simulatore e
# prova la costruzione per l'iPhone vero, senza firma.
cd "$(dirname "$0")" || exit 1
mkdir -p foto
{ security find-identity -v -p codesigning; ls ~/Library/MobileDevice/Provisioning\ Profiles ~/Library/Developer/Xcode/UserData/Provisioning\ Profiles 2>/dev/null; defaults read com.apple.dt.Xcode IDEProvisioningTeamByIdentifier 2>/dev/null; ioreg -p IOUSB -w0 | grep -oE '\+-o .*@' ; } > firma.txt 2>&1
echo "Costruisco l'app NOTTURNO. Puoi lasciare aperta questa finestra: si chiude da sola."
for ((i = 0; i < 2700; i++)); do
  if [ -f costruisci ]; then
    mv costruisci "fatto-$(date +%s)"
    echo "== $(date +%H:%M:%S) costruzione"
    xcodebuild -project Notturno.xcodeproj -scheme Notturno -configuration Release -destination 'generic/platform=iOS Simulator' -derivedDataPath /tmp/notturno-app build > in-corso.txt 2>&1
    echo "esito $?" >> in-corso.txt
    if tail -1 in-corso.txt | grep -q "esito 0"; then
      xcodebuild -project Notturno.xcodeproj -scheme Notturno -configuration Release -destination 'generic/platform=iOS' -derivedDataPath /tmp/notturno-app CODE_SIGNING_ALLOWED=NO build >> in-corso.txt 2>&1
      echo "esito iPhone $?" >> in-corso.txt
      D=$(xcrun simctl list devices available | grep -E "iPhone" | tail -1 | grep -oE "[0-9A-F-]{36}")
      xcrun simctl boot "$D" 2>/dev/null; xcrun simctl bootstatus "$D" >/dev/null 2>&1
      xcrun simctl install "$D" /tmp/notturno-app/Build/Products/Release-iphonesimulator/Notturno.app > foto/log.txt 2>&1
      for v in SEQ NOTE DRUM SMP PAD MIXER VIVO; do
        xcrun simctl terminate "$D" it.nuovaonda.notturno 2>/dev/null
        xcrun simctl launch "$D" it.nuovaonda.notturno -vista $v >> foto/log.txt 2>&1
        sleep 4; xcrun simctl io "$D" screenshot "foto/$v.png" >> foto/log.txt 2>&1
      done
    fi
    echo fatto >> in-corso.txt; mv in-corso.txt costruzione.txt
  fi
  [ -f basta ] && break
  sleep 2
done
[ -n "$D" ] && xcrun simctl shutdown "$D"
exit 0
