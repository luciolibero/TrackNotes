#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

VST3_SRC="$SCRIPT_DIR/VST3/TrackNotes.vst3"
AU_SRC="$SCRIPT_DIR/AU/TrackNotes.component"
APP_SRC="$SCRIPT_DIR/Standalone/TrackNotes.app"

VST3_DEST_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DEST_DIR="$HOME/Library/Audio/Plug-Ins/Components"
APP_DEST_DIR="/Applications"
if [ ! -w "$APP_DEST_DIR" ]; then
    APP_DEST_DIR="$HOME/Applications"
fi

echo "============================================================"
echo "  TrackNotes — Lucio Ardito (Installer macOS VST3 / AU)"
echo "============================================================"
echo ""

mkdir -p "$VST3_DEST_DIR" "$AU_DEST_DIR" "$APP_DEST_DIR"

installed_any=0

install_bundle() {
    local src="$1"
    local dest_dir="$2"
    local label="$3"
    local name
    name="$(basename "$src")"
    local dest="$dest_dir/$name"

    if [ ! -d "$src" ]; then
        echo "[!] $label non trovato in: $src (saltato)"
        return
    fi

    echo "[*] Installazione $label -> $dest"
    rm -rf "$dest"
    ditto "$src" "$dest"

    echo "    -> Rimozione quarantena Gatekeeper (xattr -cr)..."
    xattr -cr "$dest" 2>/dev/null || true

    echo "    -> Firma locale ad-hoc Apple Silicon / Intel (codesign)..."
    codesign --force --deep --sign - "$dest" >/dev/null 2>&1 || true

    installed_any=1
}

install_bundle "$VST3_SRC" "$VST3_DEST_DIR" "VST3"
install_bundle "$AU_SRC"   "$AU_DEST_DIR"   "Audio Unit (AU)"
install_bundle "$APP_SRC"  "$APP_DEST_DIR"  "App Standalone"

if [ "$installed_any" -eq 0 ]; then
    echo ""
    echo "[ERRORE] Nessun plugin trovato accanto a questo script."
    echo "Assicurati di aver estratto l'intero archivio ZIP prima di avviare Installa-TrackNotes.command."
    echo ""
    read -r -p "Premi Invio per chiudere..."
    exit 1
fi

echo ""
echo "[*] Aggiornamento cache Audio Unit di macOS (Logic Pro / GarageBand)..."
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo ""
echo "============================================================"
echo "  Installazione completata con successo!"
echo "============================================================"
echo ""
echo "Percorsi installati:"
echo "  - VST3:       $VST3_DEST_DIR/TrackNotes.vst3"
echo "  - AU:         $AU_DEST_DIR/TrackNotes.component"
echo "  - Standalone: $APP_DEST_DIR/TrackNotes.app"
echo ""
echo "Riavvia la tua DAW (Logic Pro, Ableton, Cubase, Reaper, ecc.)."
echo "Troverai il plugin sotto il produttore: Lucio Ardito -> TrackNotes"
echo ""
echo "Supporto & Ko-fi: https://ko-fi.com/lucio54341"
echo ""
read -r -p "Premi Invio per chiudere questa finestra..."
