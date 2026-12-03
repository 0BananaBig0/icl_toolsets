#!/usr/bin/env python3
"""Compare two Tessent RTL TAPs against native pin replay at unequal TCK rates."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
CORPUS = ROOT / 'tests/cases/pass/tessent/eda'
TAP = CORPUS / 'chip_top_rtl1_tessent_tap_main_fb33604de4d0ce75.icl'
FSM = CORPUS / 'chip_top_rtl1_tessent_tap_main_fsm_bf20eb113a8d5606.icl'
BOARD = HERE / 'timed_tap_board.icl'
SCAN = re.compile(r'iScan (-ir )?(ifA|ifB) (\d+) -si 0b([01]+) -so 0b([01]+)')
PROGRAM = (
    'iPDLLevel 1\niReset\n'
    'iScan -ir ifA 4 -si 15 -so 1\niApply\n'
    'iScan -ir ifB 4 -si 15 -so 1\niApply\n'
    'iScan ifA 1 -si 1 -so 0\niApply\n'
    'iScan ifB 1 -si 0 -so 0\niApply\n'
    'iScan ifA 1 -si 0 -so 0\niApply\n'
    'iScan -ir ifA 4 -si 0 -so 1\niApply\n'
    'iScan -ir ifB 4 -si 6 -so 1\niApply\n'
)


def scan_cycles(path):
    header = ['iPDLLevel 0', 'iProcsForModule TimedTaps', 'iReset']
    lines = path.read_text().splitlines()
    scans = lines[len(header):]
    if lines[:len(header)] != header or len(scans) % 2:
        raise ValueError(f'unexpected physical PDL structure in {path}')
    cycles_by_interface = {'ifA': [(0, 0, -1)], 'ifB': [(0, 0, -1)]}
    for line, apply in zip(scans[::2], scans[1::2]):
        scan = SCAN.fullmatch(line)
        if not scan or apply != 'iApply':
            raise ValueError(f'expected a physical scan and apply, got {line!r} and {apply!r}')
        instruction, interface, width, si, so = scan.groups()
        if int(width) != len(si) or len(si) != len(so):
            raise ValueError(f'scan width differs from its payload in {line!r}')
        cycles = cycles_by_interface[interface]
        cycles.extend((int(tms), 0, -1) for tms in ('1100' if instruction else '100'))
        for position, (tdi, tdo) in enumerate(zip(reversed(si), reversed(so)), 1):
            cycles.append((int(position == len(si)), int(tdi), int(tdo)))
        cycles.extend([(1, 0, -1), (0, 0, -1)])
    return cycles_by_interface


def compare(args, work):
    source = work / 'input.pdl'
    source.write_text(PROGRAM)
    output = work / 'generated.pdl'
    subprocess.run([str(args.generator.resolve()), '--icl', BOARD, TAP, FSM, '--pdl',
                    source, '--physical_pdl', '--output', output],
                   check=True, capture_output=True, timeout=30)
    cycles = scan_cycles(output)

    # Each event encodes time, TAP, reset/setup/rise/fall, TMS, TDI, and cared TDO.
    events = []
    for lane, (interface, period, offset) in enumerate((('ifA', 100, 0), ('ifB', 200, 25))):
        events.extend([(offset + 4, lane, 0, 0, 0, -1), (offset + 6, lane, 0, 1, 0, -1)])
        for i, (tms, tdi, tdo) in enumerate(cycles[interface]):
            rise = i * period + offset + 50
            events.extend([(rise - 10, lane, 1, tms, tdi, -1),
                           (rise, lane, 2, 0, 0, tdo),
                           (rise + period // 2, lane, 3, 0, 0, -1)])

    # A has finished scanning when its asynchronous reset interrupts B's high TCK.
    events.extend([(3504, 0, 0, 0, 0, -1), (3506, 0, 0, 1, 0, -1)])
    events.sort()
    if any(right[0] - left[0] <= 1 for left, right in zip(events, events[1:])):
        raise ValueError('two events overlap the simulation sample interval')
    cared = sum(event[-1] >= 0 for event in events)
    if cared != 19:
        raise ValueError(f'expected 19 TDO comparisons, got {cared}')
    event_file = work / 'events.txt'
    event_file.write_text(''.join(' '.join(map(str, event)) + '\n' for event in events))

    sim = work / 'sim'
    subprocess.run(['iverilog', '-g2012', '-s', 'timed_tap', '-o', sim,
                    HERE / 'timed_tap_replay.v', args.rtl], check=True, timeout=30)
    rtl_cmd = ['vvp', sim, f'+events={event_file}']
    native_cmd = [str(args.native.resolve()), TAP, FSM, BOARD, event_file]
    rtl = subprocess.check_output(rtl_cmd, text=True, timeout=30).splitlines()
    (work / 'rtl.trace').write_text('\n'.join(rtl) + '\n')
    if len(rtl) != len(events):
        raise ValueError(f'RTL returned {len(rtl)} snapshots for {len(events)} pin events')
    for form in ('source', 'flat'):
        trace = subprocess.check_output([*native_cmd, form], text=True, timeout=30).splitlines()
        (work / f'{form}.trace').write_text('\n'.join(trace) + '\n')
        if len(trace) != len(rtl):
            raise ValueError(f'{form} ICL returned {len(trace)} snapshots for {len(rtl)} RTL snapshots')
        for index, (reference, actual) in enumerate(zip(rtl, trace)):
            if reference != actual:
                raise ValueError(f'{form} ICL differs at event {events[index]}\n'
                                 f'RTL    {reference}\nnative {actual}')

    bad = list(events)
    care_index = next(i for i, event in enumerate(bad) if event[-1] >= 0)
    event = bad[care_index]
    bad[care_index] = (*event[:-1], 1 - event[-1])
    event_file.with_name('bad-events.txt').write_text(
        ''.join(' '.join(map(str, row)) + '\n' for row in bad))
    wrong = event_file.with_name('bad-events.txt')
    for label, command in [('rtl', ['vvp', sim, f'+events={wrong}']),
                           ('native', [*native_cmd[:-1], wrong, 'source'])]:
        result = subprocess.run(command, capture_output=True, text=True, timeout=30)
        if not result.returncode or 'TDO' not in result.stdout + result.stderr:
            raise ValueError(f'{label} did not diagnose the changed TDO comparison')
        (work / f'{label}-negative.log').write_text(result.stdout + result.stderr)

    print(f'{len(events)} pin events and {cared} TDO comparisons agree on source and flat ICL; '
          'both models reject a corrupted TDO comparison')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rtl', type=Path, required=True)
    parser.add_argument('--generator', type=Path, required=True)
    parser.add_argument('--native', type=Path, required=True)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.output:
        args.output.mkdir(parents=True)
        compare(args, args.output.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix='timed-tap-') as work:
            compare(args, Path(work))


if __name__ == '__main__':
    main()
