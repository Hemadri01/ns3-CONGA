#!/usr/bin/env python3
"""Reduce the known CONGA workload, preserving row IDs, seed and deadline.

Retain any application payload overrun. Crashes/timeouts are recorded separately
and never treated as equivalent successes. This is deletion-based reduction,
not proof of globally minimum traffic. Removed flows can change RNG consumption.
"""
import argparse
import csv
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--input', default='8_hosts_v9(prob1)/private_enterprise_load_7.csv')
parser.add_argument('--directory', default='investigation/minimize/search')
parser.add_argument('--timeout', type=int, default=600)
parser.add_argument('--max-runs', type=int, default=40)
args = parser.parse_args()
folder = ROOT / args.directory
folder.mkdir(parents=True, exist_ok=True)
with (ROOT / args.input).open() as stream:
    reader = csv.reader(stream)
    header = next(reader)
    original = list(reader)
deadline = 2 * max(float(row[5]) for row in original)
count = 0

def write_trace(path, rows):
    with path.open('w') as stream:
        writer = csv.writer(stream)
        writer.writerow(header)
        writer.writerows(rows)

def trial(rows):
    global count
    if count >= args.max_runs:
        raise StopIteration
    count += 1
    stem = folder / f'run-{count:03d}'
    trace = stem.with_suffix('.csv')
    output = Path(str(stem) + '-result.csv')
    write_trace(trace, rows)
    command = [str(ROOT / 'build/scratch/ns3.48-Conga_ECMP-debug'),
               '--runMode=Conga', '--serverCount=4', '--spineCount=2', '--leafCount=2',
               '--spineLeafCapacity=0.1', '--leafServerCapacity=0.1', '--asymCapacity2=true',
               '--ns3::TcpSocketBase::Sack=false', '--RngSeed=1', '--RngRun=1',
               f'--fixedEndTime={deadline:.17g}', f'--inputFile={trace}', f'--outputFile={output}']
    with stem.with_suffix('.log').open('w') as log:
        try:
            code = subprocess.run(command, cwd=ROOT, stdout=log, stderr=log,
                                  timeout=args.timeout).returncode
        except subprocess.TimeoutExpired:
            code = 'timeout'
    overruns = []
    if code == 0:
        with Path(str(output) + '.flows.csv').open() as stream:
            overruns = [r for r in csv.DictReader(stream)
                        if int(r['ReceivedBytes']) > int(r['ExpectedBytes'])]
    result = dict(run=count, flows=len(rows), returncode=code, overruns=overruns, command=command)
    with (folder / 'trials.jsonl').open('a') as stream:
        stream.write(json.dumps(result) + '\n')
    print(f'run {count}: {len(rows)} flows; exit={code}; overruns={len(overruns)}', flush=True)
    if overruns:
        write_trace(folder / 'best.csv', rows)
        (folder / 'best.json').write_text(json.dumps(result, indent=2) + '\n')
    return bool(overruns)

# Try early prefixes first: the earliest known excess belongs to row 742.
best = None
try:
    for size in (743, 1500, 3000, len(original)):
        candidate = original[:size]
        if trial(candidate):
            best = candidate
            break
    if best is not None:
        granularity = 2
        while len(best) > 1:
            width = (len(best) + granularity - 1) // granularity
            reduced = False
            for start in range(0, len(best), width):
                candidate = best[:start] + best[start + width:]
                if candidate and trial(candidate):
                    best = candidate
                    granularity = max(2, granularity - 1)
                    reduced = True
                    break
            if not reduced:
                if granularity >= len(best):
                    break
                granularity = min(len(best), 2 * granularity)
except StopIteration:
    print('Run budget reached; best reproducer saved.', flush=True)
print('Best flow count:', len(best) if best else 'no reproduced overrun', flush=True)
