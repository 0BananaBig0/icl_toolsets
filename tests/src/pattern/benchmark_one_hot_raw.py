#!/usr/bin/env python3
"""Scale comparison for one-hot raw routes and equivalent ScanMux routes."""

from pathlib import Path
import argparse
import re
import subprocess
import sys
import tempfile


def model(count, one_hot):
    enable = ' Enable sel;' if one_hot else ''
    lines = [
        f'Module Leg {{ ScanInPort si; SelectPort sel; ScanOutPort so {{ Source si;{enable} }} }}',
        'Module Top { ScanInPort si; SelectPort sel; CaptureEnPort ce; '
        'ShiftEnPort se; UpdateEnPort ue; TCKPort tck; ResetPort reset;',
        'Alias g0 = open;',
    ]
    for index in range(1, count):
        lines.append(f'Alias g{index} = g{index - 1};')
    gate = f'g{count - 1}'
    preceding = 'si'
    for index in range(count):
        lines += [
            f'Instance p{index} Of Leg {{ InputPort si = {preceding}; InputPort sel = ~{gate}; }}',
            f'Instance q{index} Of Leg {{ InputPort si = {preceding}; InputPort sel = {gate}; }}',
        ]
        if one_hot:
            lines.append(f'OneHotScanGroup r{index} {{ Port p{index}.so; Port q{index}.so; }}')
        else:
            lines.append(f"ScanMux r{index} SelectedBy {gate} {{ 1'b0: p{index}.so; 1'b1: q{index}.so; }}")
        preceding = f'r{index}'
    lines += [
        f'ScanRegister open {{ ScanInSource {preceding}; CaptureSource open; ResetValue 0; }}',
        'ScanOutPort so { Source open; }',
        'ScanInterface client { Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset; }',
        '}',
    ]
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description='Shared-enable one-hot and ScanMux controls')
    parser.add_argument('--binary', type=Path, required=True)
    parser.add_argument('--groups', nargs='+', type=int, default=[256, 512, 1024])
    parser.add_argument('--scans', type=int, default=8)
    args = parser.parse_args()
    success = True
    with tempfile.TemporaryDirectory(prefix='icl-onehot-shared-enable-run.') as directory:
        root = Path(directory)
        program = 'iPDLLevel 1\niReset\n' + (
            'iScan client 1 -si 0 -so 0 -stable; iApply\niNote [iGetReadData client -bin]\n'
            * args.scans
        )
        (root / 'in.pdl').write_text(program)
        for count in args.groups:
            for label, one_hot in [('mux', False), ('one-hot', True)]:
                source = model(count, one_hot)
                (root / 'in.icl').write_text(source)
                result = subprocess.run([
                    '/usr/bin/time', '-f', '%e %M', '-o', 'time.txt',
                    args.binary.resolve(), '--icl', 'in.icl', '--pdl', 'in.pdl',
                    '--output', label + '.pdl', '--model_readback',
                ], cwd=root, text=True, capture_output=True, timeout=120)
                wall, rss = (root / 'time.txt').read_text().splitlines()[-1].split()
                print(f'{label} groups={count} aliases={count} scans={args.scans} '
                      f'icl_bytes={len(source)} seconds={wall} rss_kib={rss} '
                      f'exit={result.returncode}', flush=True)
                if result.returncode:
                    print((result.stdout + result.stderr).strip(), flush=True)
                    success = False
                    continue
                output = (root / (label + '.pdl')).read_text()
                assert len(re.findall(r'^iScan client 1 -si 0b0 -so 0b0 -stable$', output, re.M)) == args.scans
                assert output.splitlines().count('iNote 0b0') == args.scans
                if one_hot:
                    assert output == (root / 'mux.pdl').read_text()
    return 0 if success else 1


if __name__ == '__main__':
    sys.exit(main())
