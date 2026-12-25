"""Offline checks. Python 3.9+, no firmware or hardware access."""
from pathlib import Path
import binascii, csv, re, statistics
from collections import Counter
base = Path(__file__).resolve().parent
logs = base / 'logs'
uefi = logs / 'uefi'
def read(v,i):
    return (uefi / f'P{v}_{i:03}.TXT').read_text(encoding='utf8')
def secs(t):
    return sum(int(a)*b for a,b in zip(t.split(':'),(3600,60,1)))
def csvrows(p):
    return list(csv.DictReader(p.open(encoding='utf-8-sig', newline='')))
def save(p, rows):
    with p.open('w',encoding='utf8',newline='') as f:
        csv.writer(f,lineterminator='\n').writerows(rows)
def check():
    if not __debug__:
        raise SystemExit('Run without -O')
    spds = [(base/'outputs/spd-audit'/f'SPD{k}001.BIN').read_bytes() for k in 'AB']
    for d in spds:
        assert len(d)==1024 and binascii.crc_hqx(d[:510],0)==int.from_bytes(d[510:512],'little')==0xa9c7
        assert d[198:202].hex()=='8a8c8212'
    assert all(x==y or 517<=j<=520 for j,(x,y) in enumerate(zip(*spds)))
    print('SPD CRC and equality outside pseudonyms OK')
    for i in [5,6]:
        s=read(16,i)
        assert 'Attempt R10=08 on 4A' in s and 'Both 00/00 after hold' in s
    runs={}
    for i in range(1,32):
        s=read(29,i)
        t=s.splitlines()[1]
        assert s.startswith(runs.get(t,''))
        runs[t]=s
    assert len(runs)==29 and sum('No event. No write.' in s for s in runs.values())==28
    assert read(29,14).count('4A:00/00 R14=00 R09/0B/33=00/00/00')==7
    print('v29:',len(runs),'runs, one event')
    rows=[['trial','mode','requested','EBS_planned','armed_rtc','next_rtc','gap_seconds','outcome']]
    for v,seq in [(30,'ACBDBDAC'),(31,'ABDCBACD')]:
        gaps=[]
        outcomes=Counter()
        for i,m in enumerate(seq,1):
            s=read(v,i)
            assert f'trial {i} ' in s and f'P{v} WAIT {m}!' in s and s.strip().endswith(f'P{v} CLOSED!')
            result=re.search(fr'^FOLLOWUP {m} (.+)$',s,re.M)[1]
            t1,t2=re.findall(r'RTC=([\d:]+)',s)[-2:]
            gap=(secs(t2)-secs(t1))%86400
            outcomes[result]+=1
            gaps.append(gap)
            if v==31:
                typ='WARM' if m in 'AB' else 'COLD'
                when='after' if m in 'BD' else 'before'
                assert f'{m} {typ} {when} ExitBootServices' in s
                rows.append([i,m,typ,when,t1,t2,gap,result])
        print('v',v,dict(outcomes),'gaps',gaps,'mean',statistics.mean(gaps))
    save(logs/'v31.csv',rows)
    linux=csvrows(logs/'linux/comparison-v1-v2.csv')
    before=[r for r in linux if r['sample']=='BEFORE_REBOOT']
    print('Linux pre-reset address samples:',Counter((r['08'],r['0a']) for r in before))
    assert len(before)==20
    print('UEFI text files:',len(list(uefi.glob('*.TXT'))))
if __name__=='__main__':
    check()

