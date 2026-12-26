"""python dump.py mel|spec set...   -> $MIR_DATASETS/mel/<set>, $MIR_DATASETS/spec/<set>"""
import os, sys, subprocess
from common import ev, WORK, BENCH
kind = sys.argv[1]
for name in sys.argv[2:]:
    d = os.path.join(ev.ROOT, kind, name)
    os.makedirs(d, exist_ok=True)
    have = set(os.listdir(d))
    rows = [l for l in open(os.path.join(WORK, f'{name}.list'), encoding='utf-8') if l.split('\t')[0] + '.f32' not in have]
    lst = os.path.join(WORK, f'todo_{kind}_{name}.list')
    open(lst, 'w', encoding='utf-8').writelines(rows)
    if rows:
        args = ['--only', 'none', '--mel', d, '--threads', '1'] if kind == 'mel' else ['--only', 'key', '--spec', d, '--threads', '1']
        subprocess.run([BENCH, '--list', lst, *args], check=True, stdout=subprocess.DEVNULL,
                       creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS)
    print(kind, name, len(os.listdir(d)))
