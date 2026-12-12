"""Check the sweep and print useful utilization, including tile clears."""
import csv

for d in (4, 8):
    rows = {}
    with open(f'results/sweep{d}.csv') as f:
        for r in csv.DictReader(f):
            m,n,k=(int(r[x]) for x in ('M','N','K'))
            p,q=(m+d-1)//d,(n+d-1)//d
            # A tile takes 1 + K + active_rows + active_cols - 2 ticks.
            expected = p*q*(k-1) + (m*q+n*p if r['policy']=='trim' else 2*d*p*q)
            assert int(r['D'])==d and int(r['cycles'])==expected
            assert int(r['useful_macs'])==m*n*k and int(r['pe_slots'])==expected*d*d
            rows.setdefault((m,n,k),{})[r['policy']]=expected
    assert len(rows)==8
    for shape, result in rows.items():
        a,b = result['pad'],result['trim']
        assert b<=a
        m,n,k = shape
        print(f"D={d} {shape}  cycles {a} -> {b}   utilization {m*n*k/(d*d*b):.2%}")
