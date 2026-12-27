#!/bin/bash
# Builds "The Lowkey Louderer Installer.pkg" from the built plug-ins.
# Usage: build-pkg.sh <dir with The Lowkey Louderer.component and The Lowkey Louderer.vst3> <output dir> <version>
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$1"; OUT="$2"; VERSION="$3"
WORK="$(mktemp -d)"

mkdir -p "$WORK/au/Library/Audio/Plug-Ins/Components" "$WORK/vst3/Library/Audio/Plug-Ins/VST3" "$OUT"
cp -R "$SRC/The Lowkey Louderer.component" "$WORK/au/Library/Audio/Plug-Ins/Components/"
cp -R "$SRC/The Lowkey Louderer.vst3" "$WORK/vst3/Library/Audio/Plug-Ins/VST3/"

for kind in au vst3; do
    # Always install to /Library, never "update" a copy found somewhere else.
    pkgbuild --analyze --root "$WORK/$kind" "$WORK/$kind.plist"
    plutil -replace 0.BundleIsRelocatable -bool NO "$WORK/$kind.plist"
done

pkgbuild --root "$WORK/au" --component-plist "$WORK/au.plist" \
    --identifier com.allmywavs.thelowkeylouderer.au --version "$VERSION" --install-location / \
    "$WORK/LowkeyLoudererAU.pkg"
pkgbuild --root "$WORK/vst3" --component-plist "$WORK/vst3.plist" \
    --identifier com.allmywavs.thelowkeylouderer.vst3 --version "$VERSION" --install-location / \
    --scripts "$HERE/scripts" "$WORK/LowkeyLoudererVST3.pkg"

mkdir -p "$WORK/resources"
cp "$HERE/background.png" "$HERE/welcome.html" "$HERE/conclusion.html" "$WORK/resources/"

cat > "$WORK/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>The Lowkey Louderer</title>
    <organization>com.allmywavs</organization>
    <domains enable_localSystem="true" enable_anywhere="false" enable_currentUserHome="false"/>
    <options customize="never" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <os-version min="11.0"/>
    <background file="background.png" mime-type="image/png" alignment="topleft" scaling="proportional"/>
    <background-darkAqua file="background.png" mime-type="image/png" alignment="topleft" scaling="proportional"/>
    <welcome file="welcome.html" mime-type="text/html"/>
    <conclusion file="conclusion.html" mime-type="text/html"/>
    <choices-outline>
        <line choice="au"/>
        <line choice="vst3"/>
    </choices-outline>
    <choice id="au" title="Audio Unit (Logic Pro)">
        <pkg-ref id="com.allmywavs.thelowkeylouderer.au"/>
    </choice>
    <choice id="vst3" title="VST3 (Ableton Live)">
        <pkg-ref id="com.allmywavs.thelowkeylouderer.vst3"/>
    </choice>
    <pkg-ref id="com.allmywavs.thelowkeylouderer.au" version="$VERSION" onConclusion="none">LowkeyLoudererAU.pkg</pkg-ref>
    <pkg-ref id="com.allmywavs.thelowkeylouderer.vst3" version="$VERSION" onConclusion="none">LowkeyLoudererVST3.pkg</pkg-ref>
</installer-gui-script>
XML

productbuild --distribution "$WORK/distribution.xml" --resources "$WORK/resources" \
    --package-path "$WORK" "$OUT/The Lowkey Louderer Installer.pkg"
rm -rf "$WORK"
echo "Built $OUT/The Lowkey Louderer Installer.pkg"
