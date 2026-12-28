#!/bin/bash
# Builds "Sucky Sucky Installer.pkg" from the built plug-ins.
# Usage: build-pkg.sh <dir with Sucky Sucky.component and Sucky Sucky.vst3> <output dir> <version>
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$1"; OUT="$2"; VERSION="$3"
WORK="$(mktemp -d)"

mkdir -p "$WORK/au/Library/Audio/Plug-Ins/Components" "$WORK/vst3/Library/Audio/Plug-Ins/VST3" "$OUT"
cp -R "$SRC/Sucky Sucky.component" "$WORK/au/Library/Audio/Plug-Ins/Components/"
cp -R "$SRC/Sucky Sucky.vst3" "$WORK/vst3/Library/Audio/Plug-Ins/VST3/"

for kind in au vst3; do
    # Always install to /Library, never "update" a copy found somewhere else.
    pkgbuild --analyze --root "$WORK/$kind" "$WORK/$kind.plist"
    plutil -replace 0.BundleIsRelocatable -bool NO "$WORK/$kind.plist"
done

pkgbuild --root "$WORK/au" --component-plist "$WORK/au.plist" \
    --identifier com.allmywavs.suckysucky.au --version "$VERSION" --install-location / \
    "$WORK/SuckySuckyAU.pkg"
pkgbuild --root "$WORK/vst3" --component-plist "$WORK/vst3.plist" \
    --identifier com.allmywavs.suckysucky.vst3 --version "$VERSION" --install-location / \
    --scripts "$HERE/scripts" "$WORK/SuckySuckyVST3.pkg"

mkdir -p "$WORK/resources"
cp "$HERE/background.png" "$HERE/welcome.html" "$HERE/conclusion.html" "$WORK/resources/"

cat > "$WORK/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Sucky Sucky</title>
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
        <pkg-ref id="com.allmywavs.suckysucky.au"/>
    </choice>
    <choice id="vst3" title="VST3 (Ableton Live)">
        <pkg-ref id="com.allmywavs.suckysucky.vst3"/>
    </choice>
    <pkg-ref id="com.allmywavs.suckysucky.au" version="$VERSION" onConclusion="none">SuckySuckyAU.pkg</pkg-ref>
    <pkg-ref id="com.allmywavs.suckysucky.vst3" version="$VERSION" onConclusion="none">SuckySuckyVST3.pkg</pkg-ref>
</installer-gui-script>
XML

productbuild --distribution "$WORK/distribution.xml" --resources "$WORK/resources" \
    --package-path "$WORK" "$OUT/Sucky Sucky Installer.pkg"
rm -rf "$WORK"
echo "Built $OUT/Sucky Sucky Installer.pkg"
