"""Summarize synthetic group runs without copying local paths or credentials."""
import csv
import json
import statistics
import sys
from collections import defaultdict
from pathlib import Path


def compare(folder):
    with (folder / 'resources.csv').open(encoding='utf-8-sig') as file:
        resources = list(csv.DictReader(file))
    for line in (folder / 'summary.jsonl').read_text().splitlines():
        item = json.loads(line)
        name = item['run']
        rows = [json.loads(row) for row in (folder / (name + '.jsonl')).read_text().splitlines()]
        idle, kernel, user = [b-a for a,b in zip(rows[0]['system'], rows[-1]['system'])]
        item['cpu_percent'] = round(100*(1-idle/(kernel+user)), 2) if kernel+user else None
        item['longest_sample_s'] = round(max((b['mono']-a['mono'] for a,b in zip(rows, rows[1:])),default=0),2)
        samples = [r for r in resources if item['start'] <= r['time'] <= item['end']]
        for key in ['rss','cpu','diskRead','diskWrite','write']:
            item[key+'_peak'] = max((int(r[key]) for r in samples if r[key].isdigit()), default=None)
        for row in (folder / (name + '.log')).read_text().splitlines():
            if ': {' in row:
                obj = json.loads(row.split(': ',1)[1])
                if 'failure' in obj or 'result' in obj:
                    item.update(obj)
                if 'prekeys_by_member' in obj:
                    item[obj['stage']] = obj['prekeys_by_member']
        print(json.dumps(item))


def trace(path):
    values = defaultdict(list)
    starts = {}
    pairs = {'spool.saved':'server.receive','device.persisted':'device.encrypt',
             'server.receive':'client.submit','client.reply':'server.receive',
             'stock.generated':'stock.generate','stock.checked':'stock.check'}
    with path.open() as file:
        for row in csv.DictReader(file):
            stage = row['stage']
            key = row['request']
            now = int(row['us'])
            starts[stage,key] = now
            values[stage].append(int(row['value']))
            if stage in pairs:
                start = starts.pop((pairs[stage],key),None)
                if start is not None:
                    values[stage+'_us'].append(now-start)
    for key, nums in sorted(values.items()):
        print(key,len(nums),statistics.median(nums),max(nums))


if __name__ == '__main__':
    path = Path(sys.argv[1])
    (compare if path.is_dir() else trace)(path)
