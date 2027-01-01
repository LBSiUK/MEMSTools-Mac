"""ldshow.py <live data csv> [from_seconds]  -> print the fast (8-parameter) block as a table, marking closed-throttle rows."""
import sys,csv
rows=list(csv.reader(open(sys.argv[1],encoding='utf-8-sig',errors='replace')))
blocks=[]; cur=None
for r in rows:
    if not r: cur=None; continue
    if r[0]=='Time': cur={'hdr':[h.strip() for h in r],'rows':[]}; blocks.append(cur); continue
    cur['rows'].append(r)
t0=float(sys.argv[2]) if len(sys.argv)>2 else 0
for b in blocks:
    if len(b['hdr'])>20: continue
    h=b['hdr']; ix={n:h.index(n) for n in h}
    print('     t    rpm    MAP   thr    ign    inj   o2   iacv  kmh')
    for r in b['rows']:
        g=lambda n: float(r[ix[n]])
        t=g('Seconds')
        if t<t0: continue
        closed=g('Throttle Angle')<=5.0
        cut=g('Injector 1 Pulse Width')==0
        print('%7.1f %5.0f %6.2f %5.1f %6.1f %6.2f %5.2f %5.0f %4.0f  %s%s'%(t,g('Engine Speed'),g('Inlet Manifold Pressure'),g('Throttle Angle'),g('Ignition Timing'),g('Injector 1 Pulse Width'),g('Upstream Oxygen Sensor Voltage'),g('Idle Air Control Valve Position'),g('Vehicle Road Speed'),'closed' if closed else '', ' CUT' if cut else ''))
