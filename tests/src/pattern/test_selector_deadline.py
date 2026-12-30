#!/usr/bin/env python3
"""Expire the scan deadline just after replay without sleeping or changing the production clock."""
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


def build_expired_generator(target, folder):
    scheduler = 'src/pattern/pattern_scheduler.cc'
    source = Path(scheduler).read_text()
    # The trial and its caller must see the same elapsed time on fallback.
    for anchor, replacement in [
        ('namespace pattern {', 'namespace pattern { static bool expired = false;'),
        ('const auto events = run->TakeControlEvents();',
         'if ((open && aligned) || (!aligned && lanes.size() == 3)) expired = true;\n'
         '    const auto events = run->TakeControlEvents();'),
        ('start + std::chrono::seconds(15)', 'start + std::chrono::seconds(expired ? -1 : 15)'),
    ]:
        assert source.count(anchor) == 1, anchor
        source = source.replace(anchor, replacement)
    copy = folder / 'scheduler.cc'
    copy.write_text(source)

    # Reuse the project's compiler and linker flags with a private object.
    recipes = subprocess.check_output(['make', '-n', '-W', scheduler, target], text=True)
    commands = [shlex.split(line) for line in recipes.splitlines() if ' -o ' in line]
    compile_cmd, = (cmd for cmd in commands if scheduler in cmd)
    link_cmd, = (cmd for cmd in commands if cmd[-2:] == ['-o', target])
    obj = compile_cmd[compile_cmd.index('-o') + 1]
    compile_cmd[compile_cmd.index(scheduler)] = copy
    for cmd in (compile_cmd, link_cmd):
        cmd[cmd.index(obj)] = folder / 'scheduler.o'
    binary = folder / 'generator'
    link_cmd[-1] = binary
    subprocess.run(compile_cmd, check=True)
    subprocess.run(link_cmd, check=True)
    return binary


def check_expiry(case, program):
    outputs = [case.root / name for name in ('result.pdl', 'result.stil')]
    for path in outputs:
        path.write_text('previous')
    error = case.run_tool(program, ok=False, extra=(
        '--top_module', 'MultiTapTop', '--stil', outputs[1],
        '--stil_timing', '100', '25', '75', '20'))
    case.assertIn('scan scheduling resource limit', error)
    for path in outputs:
        case.assertEqual(path.read_text(), 'previous')


def main():
    target = sys.argv.pop(1)
    import test_multiple_tap_scheduling as taps

    with tempfile.TemporaryDirectory() as folder:
        taps.helpers.BIN = build_expired_generator(target, Path(folder))
        case = taps.MultipleTaps()
        case.setUp()
        try:
            source, models = taps.hidden_network(4, separate=True)
            program = case.prepare(source, models.replace('TDI1', 'TDI0'), 2, '''
iReset
iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together
iWrite c0.gate 1; iApply
iWrite c0.value 3; iWrite c1.value 4; iApply -together
''')
            check_expiry(case, program)
            print('Expired aligned replay rejected with both outputs intact.')

            # The 602-slot retry completes all three lanes before expiry.
            source, models = case.serial_owners(3, 2)
            models = models.replace('TDI1', 'TDI0').replace('TDI2', 'TDI0')
            body = 'iReset\n'
            for i, word in enumerate(('001011', '110110', '001101')):
                bits = ''.join(bit * 75 for bit in word[::-1])
                body += f'iWrite c{i}.value 0b{bits}; '
            program = case.prepare(source.replace('W = 4;', 'W = 450;'), models, 3,
                                   body + 'iApply -together\n')
            check_expiry(case, program)
            print('Expired three-lane replay rejected with both outputs intact.')
        finally:
            case.doCleanups()


if __name__ == '__main__':
    main()
