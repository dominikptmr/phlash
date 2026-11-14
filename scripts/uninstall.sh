#!/bin/bash
set -euo pipefail

LABEL=local.phlash
CERT=phlash-cert

launchctl bootout "gui/$(id -u)/$LABEL" 2>/dev/null || true
rm -f "$HOME/Library/LaunchAgents/$LABEL.plist" "$HOME/.local/bin/phlash"

hashes=$(security find-identity -p codesigning | awk -v name="\"$CERT\"" '$3 == name { print $2 }' | sort -u)
for hash in $hashes; do
    security delete-identity -Z "$hash" >/dev/null
done

echo "uninstall: phlash and its '$CERT' certificate removed (config in ~/.config/phlash kept)"
echo "uninstall: remove it from System Settings → Privacy & Security → Accessibility yourself"
