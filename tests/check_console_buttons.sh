#!/bin/sh
# Regression check for Bug 4 (power / reset / Dolphin Stop ignored):
# main.cpp must register all three handlers after WPAD_Init and act on them in the loop.
cd "$(dirname "$0")/.."
f=source/main.cpp
fail=0
for need in "SYS_SetPowerCallback(" "SYS_SetResetCallback(" "WPAD_SetPowerButtonCallback(" "SYS_ResetSystem(SYS_POWEROFF" "if (power_pressed)" "= reset_pressed"; do
  grep -qF "$need" $f || { echo "missing: $need"; fail=1; }
done
# install_button_handlers() must be called after WPAD_Init() inside main().
awk '/^int main/{m=1} m&&/WPAD_Init\(\)/{w=NR} m&&/install_button_handlers\(\);/{i=NR} END{ if(!w||!i||i<w){print "install_button_handlers() not called after WPAD_Init()"; exit 1} }' $f || fail=1
[ $fail = 0 ] && echo "console_buttons: ok" || { echo "console_buttons: FAILED"; exit 1; }
