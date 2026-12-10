#!/usr/bin/env python3
"""Compare wide one-hot raw returns with an equivalent direct scan path."""

import argparse
from pathlib import Path
import subprocess
import tempfile


def model(ports, grouped, nested=False):
    lines = [
        'Module Leg { ScanInPort si; SelectPort sel; ScanOutPort so { Source si; Enable sel; } }',
        'Module Top { ScanInPort si; SelectPort sel; CaptureEnPort ce; '
        'ShiftEnPort se; UpdateEnPort ue; TCKPort tck; ResetPort reset;',
    ]
    if grouped:
        lines.extend(f'Instance b{bit} Of Leg {{ InputPort si = si; InputPort sel = mode[{bit}]; }}'
                     for bit in range(ports))
    source = 'si'
    if grouped and nested:
        source = 'b0.so'
        for bit in range(1, ports):
            lines.append(f'OneHotScanGroup r{bit} {{ Port {source}; Port b{bit}.so; }}')
            source = f'r{bit}'
    elif grouped:
        lines.append('OneHotScanGroup route {')
        lines.extend(f'Port b{bit}.so;' for bit in range(ports))
        lines.append('}')
        source = 'route'
    lines += [
        f'ScanRegister mode[{ports - 1}:0] {{ ScanInSource {source}; '
        f"CaptureSource mode; ResetValue {ports}'b1; }}",
        'ScanOutPort so { Source mode[0]; }',
        'ScanInterface client { Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset; }',
        '}',
    ]
    return '\n'.join(lines)


def run(root, binary, icl, pdl, output, extra=()):
    result = subprocess.run(['/usr/bin/time', '-f', '%e %M', '-o', 'time.txt',
                             binary, '--icl', icl, '--pdl', pdl, '--top_module', 'Top',
                             '--output', output, '--model_readback', *extra],
                            cwd=root, capture_output=True, text=True, timeout=120)
    if result.returncode:
        raise RuntimeError(result.stdout + result.stderr)
    return (root / output).read_bytes(), (root / 'time.txt').read_text().strip()


def compare(root, binaries, ports, nested):
    active = 0
    program = ['iPDLLevel 1', 'iProcsForModule Top', 'iReset']
    expected_reads = []
    for bit in (ports - 1, ports // 2, 0, ports - 1, 0, ports // 2, ports - 1, 0):
        capture = f'0b{1 << active:0{ports}b}'
        program += [f'iScan client {ports} -si 0b{1 << bit:0{ports}b} '
                    f'-so {capture}; iApply',
                    'iNote [iGetReadData client -bin]']
        expected_reads.append(f'iNote {capture}'.encode())
        active = bit
    (root / 'source.pdl').write_text('\n'.join(program) + '\n')
    reference = None
    for binary in binaries:
        for grouped in (False, True):
            (root / 'model.icl').write_text(model(ports, grouped, nested))
            output, elapsed = run(root, binary, 'model.icl', 'source.pdl',
                                  'result.pdl', ('--debug',))
            if reference is None:
                reads = [line for line in output.splitlines() if line.startswith(b'iNote 0b')]
                if reads != expected_reads or output.count(b'iScan ') != len(expected_reads):
                    raise RuntimeError(f'{binary.name}: direct scan capture mismatch at {ports} bits')
                reference = output
            label = (f'{binary.name} ports={ports} grouped={grouped} '
                     f'nested={grouped and nested} bytes={len(output)}')
            if output != reference:
                raise RuntimeError(f'{label}: output differs from the direct scan')
            print(f'{label} source seconds/rss_kib {elapsed}', flush=True)
            if grouped:
                for icl, pdl in [('debug/Top.icl', 'source.pdl'), ('model.icl', 'result.pdl')]:
                    replay, elapsed = run(root, binary, icl, pdl, 'replay.pdl')
                    if replay != reference:
                        raise RuntimeError(f'{label}: {icl}/{pdl} replay differs from the direct scan')
                    print(f'{label} {icl}/{pdl} seconds/rss_kib {elapsed}', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binaries', nargs='+', type=Path)
    parser.add_argument('--nested', action='store_true', help='arrange the outputs into nested groups')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='icl-onehot-fanout.') as directory:
        for ports in (16, 128, 512, 1024):
            compare(Path(directory), [binary.resolve() for binary in args.binaries], ports, args.nested)


if __name__ == '__main__':
    main()
