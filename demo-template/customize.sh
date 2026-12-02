# AROMA-Next Universal Root-App Bridge (KernelSU / APatch; Magisk runs update-binary directly)
SKIPUNZIP=1

BRIDGE_TMP="${TMPDIR:-/dev/tmp}/ani-bridge-$$"
rm -rf "$BRIDGE_TMP"
mkdir -p "$BRIDGE_TMP"

unzip -o "$ZIPFILE" "META-INF/com/google/android/update-binary" -d "$BRIDGE_TMP" >/dev/null 2>&1
if [ -f "$BRIDGE_TMP/META-INF/com/google/android/update-binary" ]; then
  chmod 755 "$BRIDGE_TMP/META-INF/com/google/android/update-binary"
  export BOOTMODE=true AROMA_PLAIN=1
  sh "$BRIDGE_TMP/META-INF/com/google/android/update-binary" 3 1 "$ZIPFILE"
  BRIDGE_RC=$?
else
  ui_print "! AROMA-Next bridge: update-binary not found in ZIP."
  BRIDGE_RC=1
fi

rm -rf "$BRIDGE_TMP" 2>/dev/null || true
# Self-clean launcher stub so no empty module remains in KernelSU / APatch
[ -n "$MODPATH" ] && [ -d "$MODPATH" ] && touch "$MODPATH/remove" 2>/dev/null || true
[ "$BRIDGE_RC" -eq 0 ] || abort "! AROMA-Next exited with status $BRIDGE_RC"
