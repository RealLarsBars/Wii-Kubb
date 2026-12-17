#!/bin/sh
# Regression check for Bug 1 (depth buffer not cleared): every per-frame
# GX_CopyDisp must be inside end_frame(), right after Z updates are re-enabled.
cd "$(dirname "$0")/.."
fail=0
for f in source/*.cpp source/*.c; do
  [ -f "$f" ] || continue
  # CopyDisp calls outside init_video/end_frame are not allowed.
  awk -v F="$f" '
    /^static void init_video|^static void end_frame/ { infn=$0 }
    /^}/ { infn="" }
    /^[ \t]*(\*|\/\*|\/\/)/ { next }
    /GX_CopyDisp/ && infn=="" { print F": GX_CopyDisp outside end_frame: " $0; bad=1 }
    END { exit bad }' "$f" || fail=1
done
# end_frame must enable Z updates before the copy.
awk '/^static void end_frame/,/^}/' source/main.cpp | awk '
  /GX_SetZMode\(GX_TRUE, *GX_LEQUAL, *GX_TRUE\)/ { z=1 }
  /GX_CopyDisp/ { if (!z) { print "end_frame copies before enabling Z updates"; exit 1 } ok=1 }
  END { if (!ok) { print "end_frame has no GX_CopyDisp"; exit 1 } }' || fail=1
[ $fail = 0 ] && echo "gx_frame_end: ok" || { echo "gx_frame_end: FAILED"; exit 1; }
