"""Build a disposable, offline SQLite index from this exact Git checkout.
No EFI code, shell scripts, hardware access, downloads or add-on packages.
"""
from pathlib import Path
import sqlite3,sys,json,hashlib,subprocess,csv,re
ROOT=Path(__file__).resolve().parent
def read_rows(kind):
    for line in (ROOT/f'evidence/{kind}.jsonl').read_text(encoding='utf8').splitlines():
        yield json.loads(line)
def load(db):
    tracked=subprocess.check_output(['git','ls-files','-z'],cwd=ROOT).decode().split('\0')
    db.executescript("""
    CREATE TABLE files(path TEXT PRIMARY KEY, sha256 TEXT, size INTEGER);
    CREATE TABLE lines(path TEXT, line INTEGER, raw TEXT, PRIMARY KEY(path,line));
    CREATE TABLE records(kind TEXT, stage TEXT, file TEXT, line INTEGER, obj TEXT);
    CREATE INDEX record_lookup ON records(kind,stage,file);
    CREATE TABLE registers(file TEXT,line INTEGER,addr TEXT,reg TEXT,value TEXT,stage TEXT);
    CREATE INDEX register_lookup ON registers(reg,addr,stage);
    CREATE TABLE claim_sources(id TEXT,kind TEXT,path TEXT,claim TEXT,limits_text TEXT);
    CREATE TABLE tables_csv(path TEXT,record INTEGER,fields TEXT);
    """)
    for f in filter(None,tracked):
        raw=(ROOT/f).read_bytes()
        db.execute('INSERT INTO files VALUES (?,?,?)',(f,hashlib.sha256(raw).hexdigest(),len(raw)))
        if f.lower().endswith('.bin'):continue
        txt=raw.decode('utf-8-sig')
        db.executemany('INSERT INTO lines VALUES (?,?,?)',((f,i,r) for i,r in enumerate(txt.splitlines(),1)))
        if f.lower().endswith(('.csv','.tsv')) and txt:
            delim=max([',',';','\t'],key=txt.splitlines()[0].count)
            with (ROOT/f).open(encoding='utf-8-sig',newline='') as h:
                for i,r in enumerate(csv.DictReader(h,delimiter=delim),1):
                    db.execute('INSERT INTO tables_csv VALUES(?,?,?)',(f,i,json.dumps(r,ensure_ascii=False)))
    for kind in ['stages','claims','uefi_files','outcomes','register_banks','counterexample','status_lines']:
        for row in read_rows(kind):
            f=row.get('file',row.get('path'))
            if f:assert f in tracked,f
            if row.get('line'):
                origin=row['source'] if kind=='outcomes' and row.get('source','').endswith(('.csv','.tsv')) else f
                assert db.execute('SELECT 1 FROM lines WHERE path=? AND line=?',(origin,row['line'])).fetchone()
            db.execute('INSERT INTO records VALUES (?,?,?,?,?)',(kind,row.get('stage',row.get('id')),f,row.get('line'),json.dumps(row,ensure_ascii=False)))
            if kind=='claims':
                for p in row['sources']:
                    assert p in tracked,p
                    db.execute('INSERT INTO claim_sources VALUES(?,?,?,?,?)',(row['id'],row['kind'],p,row['claim'],row['limits']))
            if kind=='register_banks':
                for reg,v in row['values'].items():
                    db.execute('INSERT INTO registers VALUES(?,?,?,?,?,?)',(f,row['line']+1+int(reg[1:],16)//16,row['addr'],reg,v,row['stage']))
    assert db.execute("SELECT COUNT(*) FROM registers").fetchone()[0]==372*64
    for p in ('README.md','README.ru.md','INDEX.md','AGENTS.md','evidence/README.md'):
        for link in re.findall(r'\]\(([^)#:]+)(?:#[^)]*)?\)',(ROOT/p).read_text(encoding='utf8')):
            assert (ROOT/p).parent.joinpath(link).exists(),(p,link)
    db.commit()
    for t in ('files','lines','records','registers','claim_sources','tables_csv'):
        print(t,db.execute('SELECT count(*) FROM '+t).fetchone()[0])
if __name__=='__main__':
    if not __debug__:raise SystemExit('Run without -O')
    if len(sys.argv)>1:
        dest=Path(sys.argv[1])
        with dest.open('xb'):pass
    else:dest=':memory:'
    db=sqlite3.connect(dest)
    try:load(db)
    finally:db.close()
