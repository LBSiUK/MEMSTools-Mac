#!/bin/bash
# autosave_live.sh [interval_seconds] [max_minutes]
# While MEMS Mapper's Live Diagnostics is running, saves the live data records every interval to
# ~/MEMSTools/livedata/auto_HHMMSS.csv.zip (each file holds every record so far; the two newest are kept).
# Stops when live diagnostics stops, the Mapper closes, or the time is up.
INT="${1:-120}"; MAXMIN="${2:-45}"; cd ~/MEMSTools && . bin/env.sh; W="$MEMS_HOME/bin/wclick.exe"; OUT="$HOME/MEMSTools/livedata"; mkdir -p "$OUT"
WOUT="Z:${OUT//\//\\}"      # the same folder as Wine sees it (Z: is /)
q(){ "$WINE" "$W" "$@" 2>/dev/null | grep -v compatdb | tr -d '\r'; }
running(){ q list "MEMS Mapper" | grep '"Done"' | grep -q 'en=1'; }
save(){
  local N="auto_$(date +%H%M%S)"
  q press "MEMS Mapper" "SaveLive Data" >/dev/null; sleep 2
  [ -z "$(q list 'Save Live Data File ...')" ] && { echo "$(date +%H:%M:%S) no save dialog"; return 1; }
  q settext 'Save Live Data File ...' Edit "$WOUT\\$N" >/dev/null; sleep 1
  q press 'Save Live Data File ...' "Save" >/dev/null; sleep 3
  [ -n "$(q list 'Information')" ] && q press "Information" "OK" >/dev/null
  if [ -s "$OUT/$N.csv.zip" ]; then echo "$(date +%H:%M:%S) saved $N.csv.zip $(stat -f %z "$OUT/$N.csv.zip") bytes  battery $(pmset -g batt | sed -n 2p | awk '{print $3}')"; ls -t "$OUT"/auto_*.csv.zip | tail -n +3 | while read -r f; do rm -f "$f"; done; else echo "$(date +%H:%M:%S) save FAILED"; return 1; fi
}
END=$(( $(date +%s) + MAXMIN*60 ))
while [ "$(date +%s)" -lt "$END" ]; do
  running || { echo "$(date +%H:%M:%S) live diagnostics is not running; stopping autosave"; exit 0; }
  save
  sleep "$INT"
done
echo "time is up"
