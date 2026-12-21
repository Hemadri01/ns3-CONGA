#!/usr/bin/env python3
"""Compare PacketSink payload results against the input trace, not IP byte counts."""
import argparse
import csv
from decimal import Decimal
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('trace', type=Path)
    parser.add_argument('delivery', type=Path)
    parser.add_argument('--require-complete', action='store_true')
    args = parser.parse_args()
    with args.trace.open(newline='') as stream:
        reader = csv.DictReader(stream)
        index_column = reader.fieldnames[0]
        expected = {}
        for row in reader:
            index = int(row[index_column])
            if index in expected:
                raise ValueError(f'Duplicate trace index {index}')
            size = Decimal(row['flow_size'])
            if size <= 0 or size != int(size):
                raise ValueError(f'Invalid integer byte count at index {index}: {size}')
            expected[index] = (row['flow_id'], int(row['sn']), int(row['dn']), int(size))
    with args.delivery.open(newline='') as stream:
        records = list(csv.DictReader(stream))
    seen = set()
    incomplete = []
    requested = delivered = 0
    for row in records:
        index = int(row['TraceIndex'])
        if index in seen:
            raise ValueError(f'Duplicate result index {index}')
        seen.add(index)
        actual = (row['FlowID'], int(row['Src']), int(row['Dst']), int(row['ExpectedBytes']))
        if actual != expected[index]:
            raise ValueError(f'Result identity/size differs from trace at index {index}')
        received = int(row['ReceivedBytes'])
        size = actual[3]
        if not 0 <= received <= size:
            raise ValueError(f'Payload overrun or negative byte count at index {index}')
        done = received == size
        if done != bool(int(row['Complete'])):
            raise ValueError(f'Incorrect completion flag at index {index}')
        if not done:
            if row['FCT(s)'] or row['CompletionTime(s)']:
                raise ValueError(f'Incomplete flow has a completion time at index {index}')
            incomplete.append((size - received, row['FlowID'], index, size, received))
        elif float(row['FCT(s)']) < 0:
            raise ValueError(f'Negative FCT at index {index}')
        requested += size
        delivered += received
    if seen != set(expected):
        raise ValueError(f'Missing or unexpected rows: {set(expected) ^ seen}')
    print(f'{len(records) - len(incomplete)}/{len(records)} flows complete')
    print(f'Requested: {requested} bytes; delivered: {delivered} bytes; missing: {requested-delivered}')
    print('All identities, requested sizes, byte bounds, and completion flags match the trace.')
    for missing, flow_id, index, size, received in sorted(incomplete, reverse=True)[:5]:
        print(f'  Incomplete {flow_id} (index {index}): {received}/{size}; missing {missing}')
    return 2 if incomplete and args.require_complete else 0


if __name__ == '__main__':
    raise SystemExit(main())
