#!/bin/sh
# Builds Veldt.app (a window onto veldt_live) and puts it in ~/Applications.
# Needs only the Command Line Tools (swiftc), not Xcode.
#   tools/mac/build_app.sh            # build and install
#   tools/mac/build_app.sh --no-install
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cmake --build "$ROOT/build" --target veldt_live
APP="$ROOT/build/Veldt.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources/viewer"
swiftc -O -framework Cocoa -framework WebKit "$ROOT/tools/mac/VeldtApp.swift" -o "$APP/Contents/MacOS/Veldt"
cp "$ROOT/build/veldt_live" "$APP/Contents/MacOS/veldt_live"
cp "$ROOT/viewer/live.html" "$ROOT/viewer/veldt-view.js" "$ROOT/viewer/veldt-view.css" "$APP/Contents/Resources/viewer/"
cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>Veldt</string>
  <key>CFBundleDisplayName</key><string>Veldt</string>
  <key>CFBundleIdentifier</key><string>local.veldt.app</string>
  <key>CFBundleExecutable</key><string>Veldt</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>0.1</string>
  <key>CFBundleVersion</key><string>1</string>
  <key>LSMinimumSystemVersion</key><string>13.0</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSAppTransportSecurity</key><dict><key>NSAllowsLocalNetworking</key><true/></dict>
  <key>VeldtWorld</key><string>$ROOT/out/world.veldt</string>
</dict></plist>
PLIST
codesign -s - --force --deep "$APP" >/dev/null 2>&1
echo "built $APP"
if [ "$1" != "--no-install" ]; then
  mkdir -p "$HOME/Applications"
  rm -rf "$HOME/Applications/Veldt.app"
  cp -R "$APP" "$HOME/Applications/Veldt.app"
  echo "installed $HOME/Applications/Veldt.app"
fi
