#!/bin/bash
# Builds "Plugin CPU Checker Installer.pkg" from the built app.
# Usage: build-pkg.sh <path to Plugin CPU Checker.app> <output dir> <version>
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
APP="$1"; OUT="$2"; VERSION="$3"
WORK="$(mktemp -d)"
mkdir -p "$WORK/root/Applications" "$WORK/resources" "$OUT"
cp -R "$APP" "$WORK/root/Applications/"
# Always install to Applications, never "update" a copy found somewhere else.
pkgbuild --analyze --root "$WORK/root" "$WORK/app.plist"
plutil -replace 0.BundleIsRelocatable -bool NO "$WORK/app.plist"
pkgbuild --root "$WORK/root" --component-plist "$WORK/app.plist" --identifier com.allmywavs.plugincpuchecker \
    --version "$VERSION" --install-location / "$WORK/PluginCPUChecker.pkg"
cp "$HERE/welcome.html" "$HERE/conclusion.html" "$WORK/resources/"
cat > "$WORK/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Plugin CPU Checker</title>
    <organization>com.allmywavs</organization>
    <domains enable_localSystem="true" enable_anywhere="false" enable_currentUserHome="false"/>
    <options customize="never" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <os-version min="11.0"/>
    <welcome file="welcome.html" mime-type="text/html"/>
    <conclusion file="conclusion.html" mime-type="text/html"/>
    <choices-outline><line choice="app"/></choices-outline>
    <choice id="app" title="Plugin CPU Checker"><pkg-ref id="com.allmywavs.plugincpuchecker"/></choice>
    <pkg-ref id="com.allmywavs.plugincpuchecker" version="$VERSION" onConclusion="none">PluginCPUChecker.pkg</pkg-ref>
</installer-gui-script>
XML
productbuild --distribution "$WORK/distribution.xml" --resources "$WORK/resources" --package-path "$WORK" "$OUT/Plugin CPU Checker Installer.pkg"
rm -rf "$WORK"
