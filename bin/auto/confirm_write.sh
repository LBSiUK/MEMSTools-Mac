#!/bin/bash
# confirm_write.sh dry|go
# Opens the Flasher's Confirm Write dialog, unticks "Clear adaptations", "Clear diagnostic
# information" and "Learn immobiliser code" (by a posted click on each tick box), screenshots the
# dialog and counts dark pixels in each tick box, then presses "Map Only" (go, only if all five
# boxes read as unticked and the speed is the first entry, 1x) or "Cancel". Any doubt -> Cancel.
# Needs: bin/auto/winlist (swiftc winlist.swift -o winlist) and a venv with pillow at bin/auto/venv.
# Usual call: confirm_write.sh dry 100, look at logs/cw_dry_after.png, then confirm_write.sh go 100.
MODE="$1"; S="$HOME/MEMSTools/bin/auto"; OUT="$HOME/MEMSTools/logs"; THRESH="${2:-999999}"
cd ~/MEMSTools && . bin/env.sh; W="$MEMS_HOME/bin/wclick.exe"
q(){ "$WINE" "$W" "$@" 2>/dev/null | grep -v compatdb | tr -d '\r'; }
shot(){ local ID=$("$S/winlist" | awk -F'\t' '$3=="wine" && $4=="Confirm Write"{print $1}' | head -1); [ -n "$ID" ] && screencapture -x -o -l"$ID" "$1"; }
q press "MEMS Flasher" "Write"; sleep 2
L=$(q list "Confirm Write"); [ -z "$L" ] && { echo "NO DIALOG"; exit 1; }
ROWS=$(echo "$L" | awk '/TMemsCheckbox/{h=$1; sub(/^0+/,"",h); match($0,/\[[0-9]+,[0-9]+/); split(substr($0,RSTART+1,RLENGTH-1),a,","); print a[2]" "a[1]" "h}' | sort -n)
BOXES=($(echo "$ROWS" | awk '{print $3}')); XY=($(echo "$ROWS" | awk '{print $2","$1}'))
COMBO=$(echo "$L" | awk '/TComboBox/{h=$1; sub(/^0+/,"",h); print h}' | head -1)
[ "${#BOXES[@]}" = 5 ] || { echo "UNEXPECTED BOX COUNT"; q press "Confirm Write" "Cancel"; exit 1; }
shot "$OUT/cw_${MODE}_before.png"; B=$("$S/venv/bin/python" -I "$S/boxes.py" "$OUT/cw_${MODE}_before.png" "${XY[@]}"); echo "before: $B   (boot adapt verify diag immo)"
read -r _ _ b0 b1 b2 b3 b4 <<< "$B"; DARK=($b0 $b1 $b2 $b3 $b4)
for i in 1 3 4; do
  if [ "${DARK[$i]}" -gt "$THRESH" ]; then q post "#${BOXES[$i]}" 0x0201 1 786446 >/dev/null; q post "#${BOXES[$i]}" 0x0202 0 786446 >/dev/null; fi
done
sleep 1
shot "$OUT/cw_${MODE}_after.png"; A=$("$S/venv/bin/python" -I "$S/boxes.py" "$OUT/cw_${MODE}_after.png" "${XY[@]}"); echo "after:  $A"
read -r _ _ a0 a1 a2 a3 a4 <<< "$A"
SEL=$(q send "#$COMBO" 0x0147 0 0 | awk '{print $2}')
OK=1; for v in $a0 $a1 $a2 $a3 $a4; do [ -n "$v" ] && [ "$v" -le "$THRESH" ] || OK=0; done
echo "speed index: $SEL   all unticked: $OK"
if [ "$MODE" = "go" ] && [ "$OK" = 1 ] && [ "$SEL" = "0" ] && [ -n "$(q list "Confirm Write")" ]; then
  q press "Confirm Write" "Map Only"; echo "MAP ONLY PRESSED at $(date +%H:%M:%S)"
else
  q press "Confirm Write" "Cancel"; echo "cancelled (mode=$MODE ok=$OK speed=$SEL)"
fi
