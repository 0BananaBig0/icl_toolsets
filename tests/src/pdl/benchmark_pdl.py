#!/usr/bin/env python3
"""Measure PDL CLI parsing/formatting time and peak RSS on generated inputs."""
import argparse
import json
import platform
from pathlib import Path
import statistics
import subprocess
import tempfile
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary', default='build/pdl-format')
    parser.add_argument('--sizes', type=int, nargs='+')
    parser.add_argument('--repeat', type=int, default=3)
    inputs = parser.add_mutually_exclusive_group()
    inputs.add_argument('--argument-chain', action='store_true',
                        help='test strict level-0 calls with overlapping range and data arguments')
    inputs.add_argument('--clock-chain', action='store_true',
                        help='use strict mode and interpret sizes as procedure counts')
    inputs.add_argument('--shared-clocks', action='store_true',
                        help='reuse each indexed clock setup across many level-0 callers')
    inputs.add_argument('--split-clocks', action='store_true',
                        help='put a symbolic declaration between two shared clock procedures')
    inputs.add_argument('--clock-alternatives', action='store_true',
                        help='reuse a long clock argument across many ambiguous loops')
    args = parser.parse_args()
    if args.sizes is None and args.argument_chain:
        args.sizes = [24, 48, 72, 144]
    if args.sizes is None:
        clocks = (args.clock_chain or args.shared_clocks or
                  args.split_clocks or args.clock_alternatives)
        args.sizes = [500, 1000, 2000, 5000] if clocks else [100_000, 1_000_000]
    if args.repeat < 1 or any(size < 1 for size in args.sizes):
        parser.error('sizes and repeat must be positive')
    binary = str(Path(args.binary).resolve())
    print(json.dumps({'platform': platform.platform(), 'binary': binary}))
    with tempfile.TemporaryDirectory() as directory:
        rss_file = Path(directory) / 'rss.txt'
        for size in args.sizes:
            header = b'iPDLLevel 1 -version STD_1687_2014\niProcsForModule Demo\niProc run {} {\n'
            command = b'iWrite reg[7:0] 0xA5; iApply\n'
            source = header + command * max(1, size // len(command)) + b'}\n'
            command_line = [binary]
            if args.clock_chain:
                command_line.append('--strict-ieee')
                header = ('iPDLLevel 0 -version STD_1687_2014\niProcsForModule M\n'
                          'iProc f0 {} { iClock c0; }\n')
                source = (header + ''.join(
                    f'iProc f{i} {{}} {{ iClock c{i}; iCall f{i-1}; }}\n'
                    for i in range(1, size))).encode()
            if args.shared_clocks or args.split_clocks:
                command_line.append('--strict-ieee')
                header = 'iPDLLevel 0 -version STD_1687_2014\niProcsForModule M\n'
                needs = 'iRunLoop 1 -sck a(0); iRunLoop 1 -sck extra;'
                setup = ''.join('iProc ' + port + ' {} { ' +
                                ''.join(f'iClock {port}({i});' for i in range(size)) +
                                (needs if args.split_clocks and port == 'b' else '') +
                                ' }\n' for port in ('a', 'b'))
                body = ('iClock $k; iCall b;' if args.split_clocks else
                        'iClock b($k); iRunLoop 1 -sck b(0);')
                calls = ''.join(f'iProc f{i} {{k}} {{ iCall a; {body} }}\n' for i in range(size))
                source = (header + setup + calls).encode()
            if args.clock_alternatives:
                command_line.append('--strict-ieee')
                name = 'x' * (20 * size)
                setup = ''.join(f'iPrefix p{i}; iClock $y; ' for i in range(size))
                loops = ''.join(f'iRunLoop 1 -sck p{i}.a; ' for i in range(size))
                source = ('iPDLLevel 0 -version STD_1687_2014\niProcsForModule M\n'
                          f'iProc f {{{name} y}} {{ iClock ${name}; {setup}iPrefix -; {loops}}}\n').encode()
            if args.argument_chain:
                command_line.append('--strict-ieee')
                header = ('iPDLLevel 0 -version STD_1687_2014\niProcsForModule M\n'
                          'iProc f0 {a b c} { iWrite r($a:$b) $c; iApply; }\n')
                calls = ''.join(
                    f'iProc f{i} {{a b c}} {{ iCall f{i-1} $a $b $c; '
                    f'iCall f{i-1} {i} $b $c; iCall f{i-1} $a $b {i}; }}\n'
                    for i in range(1, size + 1))
                source = (header + calls +
                          f'iProc g {{}} {{ iCall f{size} 0 {max(1000, size * 2)} 0; }}\n').encode()
            times, rss = [], []
            for _ in range(args.repeat):
                start = time.perf_counter()
                run = subprocess.run(
                    ['/usr/bin/time', '-f', '%M', '-o', str(rss_file), *command_line],
                    input=source, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                    timeout=60)
                elapsed = time.perf_counter() - start
                if run.returncode:
                    raise RuntimeError(run.stderr.decode(errors='replace'))
                times.append(elapsed)
                rss.append(int(rss_file.read_text()))
            print(json.dumps({'input_bytes': len(source), 'runs': args.repeat,
                              'wall_seconds_median': round(statistics.median(times), 4),
                              'peak_rss_kib_max': max(rss)}))


if __name__ == '__main__':
    main()
