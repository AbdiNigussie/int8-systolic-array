"""Closed-form schedule via independent chunk completion times, in clock ticks."""
import csv
from pathlib import Path

def tile(r,c,k,d,banks,bw):
    packet=16*d  # 8 K steps, two D-byte boundary vectors per step
    end=[]
    supplied=wait=overlap=0
    for p in range(0,k,8):
        free=end[-banks] if len(end)>=banks else 0
        previous=end[-1] if end else 0
        begin=max(free,supplied)
        supplied=begin+packet//bw
        wait+=max(0,supplied-previous)
        overlap+=max(0,min(previous,supplied)-begin)
        end.append(max(supplied,previous)+min(8,k-p)+r+c-2)
    assert wait+overlap==len(end)*packet//bw
    drain=4*d*d//bw
    return (1+end[-1]+drain,wait,overlap,drain,len(end)*packet,4*d*d,
            k,len(end)*(r+c-2),1)


def predict(m,n,k,d,banks,bw):
    tiles=[tile(min(m-i,d),min(n-j,d),k,d,banks,bw)
           for i in range(0,m,d) for j in range(0,n,d)]
    return tuple(map(sum,zip(*tiles)))


def verify():
    rows=[]
    for d in [4,8]:
        for banks in [1,2]:
            with open(f"results/stream{d}_{banks}.csv") as f:
                part=list(csv.DictReader(f))
            assert len(part)==32
            for row in part:
                m,n,k,bw=[int(row[x]) for x in ["M","N","K","Bpc"]]
                metric=predict(m,n,k,d,banks,bw)
                actual=tuple(int(row[x]) for x in "cycles wait overlap drain in_bytes out_bytes".split())
                assert actual==metric[:6],(row,metric)
                assert actual[0]==actual[1]+actual[3]+sum(metric[6:])
                r=(m+d-1)//d
                c=(n+d-1)//d
                ideal=r*c*(k-1)+m*c+n*r
                row.update(k_steps=metric[6],skew_ticks=metric[7],clears=metric[8],
                    initial_fill=metric[8]*16*d//bw,refill_wait=actual[1]-metric[8]*16*d//bw,
                    capacity_bytes=16*d*banks,ideal_cycles=ideal,useful_macs=m*n*k,
                    utilization=round(m*n*k/(d*d*actual[0]),6))
                rows.append(row)
    groups={}
    for r in rows:
        groups.setdefault((r["M"],r["N"],r["K"]),set()).add(r["digest"])
    assert len(groups)==8 and all(len(x)==1 for x in groups.values())
    assert len({tuple(r[k] for k in ("M","N","K","D","banks","Bpc")) for r in rows})==128
    with open("results/bandwidth.csv","w",newline="") as f:
        w=csv.DictWriter(f,rows[0].keys(),lineterminator="\n")
        w.writeheader()
        w.writerows(rows)
    print("PASS 128 cycle/transfer comparisons and matched input digests")

if __name__=="__main__":
    # Two 4x4 full chunks, 8 B/cycle. 8 ticks per fill, 14 per compute.
    assert tile(4,4,16,4,1,8)==(53,16,0,8,128,64,16,12,1)
    assert tile(4,4,16,4,2,8)==(45,8,8,8,128,64,16,12,1)
    verify()
