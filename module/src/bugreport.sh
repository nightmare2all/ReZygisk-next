#!/system/bin/sh
# Manual diagnostic helper for the experimental custom hiding fork.
# Run as root: sh /data/adb/modules/rezygisk/bugreport.sh [output-file]

set -u

MODDIR=${0%/*}
OUT="${1:-/data/adb/rezygisk/bugreport-$(date +%Y%m%d-%H%M%S).txt}"

case "$OUT" in
  */*) mkdir -p "${OUT%/*}" 2>/dev/null || true ;;
esac
if [ -L "$OUT" ]; then
  echo "Refusing to write report to symlink: $OUT" >&2
  exit 1
fi
if ! ( set -C; : > "$OUT" ) 2>/dev/null; then
  echo "Cannot create report at $OUT (choose a new path and run as root)" >&2
  exit 1
fi

chmod 600 "$OUT" 2>/dev/null || true

{
  echo "ReZygisk custom-hiding bug report"
  echo "generated: $(date)"
  echo "android: $(getprop ro.build.version.release 2>/dev/null)"
  echo "sdk: $(getprop ro.build.version.sdk 2>/dev/null)"
  echo "kernel: $(uname -a 2>/dev/null)"
  echo

  echo "== module version =="
  if [ -f "$MODDIR/module.prop" ]; then
    grep -E '^(id|name|version|versionCode)=' "$MODDIR/module.prop" 2>/dev/null || true
  fi
  for bin in "$MODDIR/bin/zygiskd64" "$MODDIR/bin/zygiskd32"; do
    if [ -x "$bin" ]; then
      echo "binary: ${bin##*/}"
      "$bin" version 2>&1 || true
    fi
  done
  echo

  echo "== root implementation =="
  for bin in "$MODDIR/bin/zygiskd64" "$MODDIR/bin/zygiskd32"; do
    if [ -x "$bin" ]; then
      "$bin" root 2>&1 || true
      break
    fi
  done
  echo

  echo "== KernelSU UAPI status =="
  if [ -f /data/adb/rezygisk/uapi.status ]; then
    cat /data/adb/rezygisk/uapi.status 2>/dev/null || true
  else
    echo "uapi.status not found"
  fi
  echo

  echo "== custom_hiding.conf (target list redacted) =="
  if [ -f "$MODDIR/custom_hiding.conf" ]; then
    sed -e 's/^[[:space:]]*target_uids[[:space:]]*=.*/target_uids=<redacted>/' \
        "$MODDIR/custom_hiding.conf" 2>/dev/null || true
  else
    echo "custom_hiding.conf not found"
  fi
  echo

  echo "== module status =="
  if [ -f "$MODDIR/module.prop" ]; then
    grep -E '^description=' "$MODDIR/module.prop" 2>/dev/null || true
  fi
  if [ -f /data/adb/rezygisk/state.json ]; then
    cat /data/adb/rezygisk/state.json 2>/dev/null || true
  else
    echo "state.json not found"
  fi
  if [ -f /data/adb/rezygisk/crash_guard.status ]; then
    echo "crash_guard.status:"
    cat /data/adb/rezygisk/crash_guard.status 2>/dev/null || true
  fi
  echo

  echo "== recent logs (redacted) =="
  if command -v logcat >/dev/null 2>&1; then
    logcat -d -t 400 2>/dev/null \
      | grep -E '(^|[^A-Za-z0-9_])(d32|d64|core32|core64|pt32|pt64|inj32|inj64|dc32|dc64|elf32|elf64)([^A-Za-z0-9_]|$)' \
      | tail -n 300 \
      | sed -e 's#/data/user/[0-9][0-9]*/[^ ]*#/data/user/<redacted>#g' \
            -e 's#/data/data/[^ ]*#/data/data/<redacted>#g' \
            -e 's#uid=[0-9][0-9]*#uid=<redacted>#g' \
            -e 's#u0_a[0-9][0-9]*#u0_a<redacted>#g' || true
  else
    echo "logcat not available"
  fi
} >> "$OUT"

echo "Bug report written to $OUT"
