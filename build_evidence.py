"""Deterministic offline evidence export. Python 3.9+. No hardware, network or shell."""
import csv, json, hashlib, re
from collections import Counter
from pathlib import Path
ROOT=Path(__file__).resolve().parent
DEST=ROOT/'evidence'
DEST.mkdir(exist_ok=True)
def rel(p):return p.relative_to(ROOT).as_posix()
def read(p):return p.read_text(encoding='utf-8-sig')
def table(p,sep=','):
    with (ROOT/p).open(encoding='utf-8-sig',newline='') as f:
        return list(csv.DictReader(f,delimiter=sep))
def export(name,rows):
    with (DEST/(name+'.jsonl')).open('w',encoding='utf8',newline='\n') as f:
        for obj in rows:f.write(json.dumps(obj,ensure_ascii=False,separators=(',',':'))+'\n')
    print(name,len(rows))
def sha(b):return hashlib.sha256(b).hexdigest()
def at(p):
    assert (ROOT/p).is_file(),p
    return p
def version(p,s):
    if p.name.startswith('PMIC'):return 'v%02d'%int(re.search('PMIC v([234])',s)[1])
    for prefix,n in [('HUBS',5),('TEST',6),('BUS_',7),('AMD_',8),('CLR_',9),('AB10',10),('TMP_',11),('SEQ_',12),('MON_',13)]:
        if p.name.startswith(prefix):return 'v%02d'%n
    return 'v'+re.match(r'P(\d\d)_',p.name)[1]
def ulog(name):return at('logs/uefi/'+name)
def gap(s):
    vals=[sum(int(x)*y for x,y in zip(t.split(':'),(3600,60,1))) for t in re.findall(r'RTC=([\d:]+)',s)]
    return (vals[-1]-vals[-2])%86400
def main():
    if not __debug__:raise SystemExit('Run with assertions enabled')
    stages={r['id']:r for r in table('history/stages.tsv','\t')}
    assert len(stages)==33
    for v,row in stages.items():
        row['source']=at('uefi/'+row['source']+'.c' if v.startswith('v') else row['source'])
        at(row['evidence'])
        row['files']=[]
    docs=[];banks=[];pairs=[];outcomes=[]
    for p in sorted((ROOT/'logs/uefi').glob('*.TXT')):
        s=read(p);v=version(p,s);f=rel(p);lines=s.splitlines()
        stages[v]['files'].append(f)
        rtc=re.search(r'RTC=([\d:]+)',s)
        rtc=rtc[1] if rtc else None
        group=None
        if rtc and v in ('v15','v16','v17','v18','v19','v20','v21','v29'):
            group=v+'@'+rtc
        elif v in ('v10','v11','v12','v13','v14'):
            group=v+'#'+str((int(p.stem[-3:])+1)//2)
        docs.append(dict(stage=v,path=f,header=lines[0],lines=len(lines),first_rtc=rtc,candidate_group=group,
                         sha256_lf=sha(s.encode())))
        for j,l in enumerate(lines):
            # Accept only explicitly addressed four-row banks, never guess which device.
            m=re.match(r'^(?:PMIC |Address )(48|4A)(?:\s|$)',l)
            if m and j+4<len(lines):
                data={}
                for block in range(4):
                    tokens=lines[j+1+block].split()
                    if len(tokens)!=17 or tokens[0]!='R%X0'%block:break
                    for k,t in enumerate(tokens[1:]):
                        assert re.fullmatch(r'[0-9a-fA-F]{2}|xx|--',t)
                        data['R%02X'%(block*16+k)]=t
                if len(data)==64:
                    banks.append(dict(stage=v,file=f,line=j+1,addr=m[1],values=data))
            # Do not mistake R39/R3A prefixes or ADC fields for R08/R0A.
            m=re.search(r'(?<!\w)48(?: R08/R0A=|: *)([0-9A-F]{2})/([0-9A-F]{2})(?!/).*?4A(?: R08/R0A=|: *)([0-9A-F]{2})/([0-9A-F]{2})(?!/)',l)
            if m and v not in ('v19','v20','v21','v25','v26'):
                pairs.append(dict(stage=v,file=f,line=j+1,label=l[:m.start()].strip(),pair48=list(m.groups()[:2]),pair4A=list(m.groups()[2:])))
        if v in ['v27','v28','v30','v31']:
            m=re.search(r'^FOLLOWUP (.) (.+)$',s,re.M)
            assert m
            outcomes.append(dict(stage=v,file=f,mode=m[1],reported=m[2],gap_s=gap(s),source='followup field',line=s[:m.start()].count('\n')+1))
        if v=='v23':
            label=re.search('^USER (.+)$',s,re.M)
            assert label and 'FOLLOWUP '+p.name+' ' in s
            outcomes.append(dict(stage=v,file=f,reported=label[1],source='followup appended to same trial file',
                                 line=s[:label.start()].count('\n')+1))
        if v=='v10' and 'Ready for warm reset' in s:
            number=int(p.stem[-3:])//2
            mode=re.search(r'Mode (.) ',s)[1]
            assert mode=='ABAB'[number-1]
            outcomes.append(dict(stage=v,file=f,mode=mode,reported='DIRECT' if number<=2 else 'HANG',
                                 source='history/stages.tsv',line=11,association='owner report by order'))
    assert len(docs)==252
    for i in [1,2]:
        stage='linux'+str(i)
        stages[stage]['files']=[rel(p) for p in sorted((ROOT/f'logs/linux/v{i}').rglob('*')) if p.is_file()]
        for t in range(1,6 if i==1 else 7):
            folder=f'logs/linux/v{i}'
            r=ROOT/folder/f'RES{t}.TXT'
            status=re.search(r'outcome=(\w+)',read(r))[1] if r.exists() else 'MISSING'
            outcomes.append(dict(stage=stage,trial=t,file=at(f'{folder}/T{t}-1/PMIC.TXT'),reported=status,
                                 source=rel(r) if r.exists() else None))
    early=table('logs/v11-v18-restarts.csv',';')
    assert len(early)==44
    for line,r in enumerate(early,2):
        outcomes.append(dict(stage=r['Версия'],file=ulog(r['Файл']),source='logs/v11-v18-restarts.csv',line=line,
                             reported={'Успех':'DIRECT','Зависание':'HANG'}[r['Заявленный исход']],
                             excluded=r['Группа']=='Исключено',group=r['Группа'],note=r['Примечание'],
                             entry=r['Первый замер 48 | 4A'],before_reset=r['Перед сбросом 48 | 4A'],r10_count=int(r['Команд очистки R10'])))
    for r in table('logs/v27-confirmed.csv'):
        obj=next(t for t in outcomes if t['file']==ulog(r['File']))
        obj['owner_followup']=r['UserConfirmed']
    assert read(ROOT/ulog('P16_006.TXT')).startswith(read(ROOT/ulog('P16_005.TXT')))
    # Compare observed fields, retaining xx (skipped) positions.
    contrast=[]
    for stem in ('P17_014','P17_019','P18_005'):
        f=ulog(stem+'.TXT')
        b=[r for r in banks if r['file']==f]
        assert [x['addr'] for x in b]==['48','4A','48','4A']
        assert all([x['values'][k] for k in ('R08','R0A')]==(['08','02'] if i<2 else ['00','00']) for i,x in enumerate(b))
        sig=sha(json.dumps([x['values'] for x in b],sort_keys=True).encode())
        outcome=next(t for t in outcomes if t['file']==f)
        contrast.append(dict(file=f,snapshot_lines=[x['line'] for x in b],observed_signature=sig,reported=outcome['reported']))
    assert len(set(r['observed_signature'] for r in contrast))==1
    assert len(set(r['reported'] for r in contrast))==2
    for addr in ('48','4A'):
        raw=bytes.fromhex(read(ROOT/f'outputs/sy5888/SY5888-{addr}-R40-6F.hex'))
        for i in (1,2):
            s=read(ROOT/ulog('P24_001.TXT')).split(f'READ{i} @{addr} n=48\n')[1]
            assert raw==bytes.fromhex(' '.join(l[4:] for l in s.splitlines()[:3]))
    for fname,records in [('stages',list(stages.values())),('uefi_files',docs),('register_banks',banks),('status_lines',pairs),('outcomes',outcomes),('counterexample',contrast)]:
        export(fname,records)
    print(Counter((r['Группа'],r['Заявленный исход']) for r in early))
if __name__=='__main__':main()
