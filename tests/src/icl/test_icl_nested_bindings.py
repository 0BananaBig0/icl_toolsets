"""Exercise parameter sharing and resource diagnostics in strict ICL."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from lsp_test import Client


def hierarchy(depth, distinct=False, value=1):
    # Each new module doubles the number of paths to the leaf.
    lines = ["Module M0 { Parameter P=1; DataInPort d; Attribute a=$P'b0; }"]
    for i in range(1, depth + 1):
        lines.append(f"Module M{i} {{ Parameter P=1; DataInPort d;")
        for bit in (0, 1):
            expr = f"$P*2+{bit}" if distinct else "$P"
            lines.append(f"  Instance u{bit} Of M{i-1} {{ Parameter P={expr}; InputPort d=d; }}")
        lines.append("}")
    lines.append(f"Module Top {{ DataInPort d; Instance root Of M{depth} "
                 f"{{ Parameter P={value}; InputPort d=d; }} }}")
    return "\n".join(lines) + "\n"


def repeated_literals(literal, right=None, depth=13, top_width=2):
    # Each level rewrites one parameter with the same value at both sites.
    lines = []
    for i in range(depth + 1):
        lines.append(f'Module M{i} {{ DataInPort d;')
        lines.append(f'  Parameter W={top_width if i == depth else 2};')
        if i == 0:
            lines.append("  Attribute a=$W'b11;")
        lines.extend(f'  Parameter P{j}={literal};' for j in range(depth))
        if i:
            for name in ('l', 'r'):
                lines.append(f'  Instance {name} Of M{i-1} {{ InputPort d=d;')
                lines.append('    Parameter W=$W;')
                local = right if name == 'r' and right else literal
                for j in range(depth):
                    value = local if j == i - 1 else f'$P{j}'
                    lines.append(f'    Parameter P{j}={value};')
                lines.append('  }')
        lines.append('}')
    return '\n'.join(lines) + '\n'


def equivalent_periods(depth, short=False, reverse=False):
    # Construct the same alternating bits from two different periods.
    # Their least common multiple grows quadratically in 2**depth.
    lines = ["Module C { DataInPort d; Parameter V=1'b0; }",
             "Module T { DataInPort d; Parameter X0=2'b10; Parameter Y0=4'b1010;"]
    for name, count in [('X', depth), ('Y', depth - 1)]:
        for i in range(count):
            lines.append(f'Parameter {name}{i+1}=${name}{i},${name}{i};')
    if short:
        left, right = f'$X{depth},$X0', f'$Y{depth-1},$X0'
    else:
        lines.extend([f'Parameter A0=$X{depth},$Y0;', f'Parameter B0=$Y{depth-1},$X0;'])
        for i in range(depth):
            lines.append(f'Parameter A{i+1}=$A{i},$A{i}; Parameter B{i+1}=$B{i},$B{i};')
        left, right = f'$A{depth},$A0', f'$B{depth},$B1'
    if reverse:
        left, right = right, left
    lines.extend([f'Instance l Of C {{ Parameter V={left}; InputPort d=d; }}',
                  f'Instance r Of C {{ Parameter V={right}; InputPort d=d; }}', '}'])
    return '\n'.join(lines) + '\n'


def inherited_patterns(depth, register=False):
    width = (2 * (1 << depth) + 4) * ((1 << depth) + 1)
    bus = f'[{width-1}:0]'
    ports = f"DataInPort d{bus}; Parameter V={width}'b0; Parameter W={width}'b0;"
    checks = (f'DataRegister r{bus} {{ ResetValue $V; DefaultLoadValue $W; }}'
              if register else f'Alias a{bus}=d {{ iApplyEndState $V; }} '
                               f'Alias b{bus}=d {{ iApplyEndState $W; }}')
    top = equivalent_periods(depth)
    top = top[top.index('Module T'):top.index('Instance l')]
    top = top.replace('DataInPort d;', f'DataInPort d{bus};')
    return (f'Module C {{ {ports} {checks} }}\n'
            f'Module Mid {{ {ports} Instance m Of C {{ InputPort d=d; '
            'Parameter V=$V; Parameter W=$W; } }\n' + top +
            f'Instance t Of Mid {{ InputPort d=d; Parameter V=$A{depth},$A0; '
            f'Parameter W=$B{depth},$B1; }} }}\n')


def main(build):
    flags = ['--strict-ieee']
    cli = [build / 'icl-format', *flags]
    client = Client(build / 'icl-lsp', args=flags)
    uri = 'file:///nested-bindings.icl'
    warning = 'nested parameter checks incomplete'
    fixtures = Path(__file__).resolve().parents[2] / 'cases/ieee1687/validation.json'
    active = json.loads(fixtures.read_text())['R06-adjacent']['source']
    cases = [(hierarchy(20, distinct=True), warning),
             (active + hierarchy(16, distinct=True), warning),
             (repeated_literals("65'h10000000000000000"), ''),
             (repeated_literals("65'h10000000000000000", top_width=1),
              'truncates significant bits'),
             (repeated_literals("'h10000000000000000"), ''),
             (repeated_literals("4'bX001"), ''),
             (repeated_literals("4'b1010", "2'b10,2'b10"), ''),
             (repeated_literals("128'h" + "A" * 32,
                                "64'h" + "A" * 16 + ",64'h" + "A" * 16, top_width=1),
              'truncates significant bits'),
             (repeated_literals("'h10000000000000000", "'H1_0000_0000_0000_0000",
                                top_width=1), 'truncates significant bits'),
             (repeated_literals("8'bX010X010", "4'bX010,4'bX010"), ''),
             (repeated_literals("8'bX010X010", "4'bX010,4'b1010"), warning),
             (repeated_literals("128'h1", "64'h0,64'h1", top_width=1),
              'truncates significant bits'),
             (equivalent_periods(25), ''),
             (equivalent_periods(25, short=True), ''),
             (equivalent_periods(25, short=True, reverse=True), ''),
             (inherited_patterns(25), ''),
             (inherited_patterns(25, register=True), ''),
             (hierarchy(1024), ''),
             (hierarchy(32, value=2), ''),
             (hierarchy(32, value=0), 'positive integer width')]
    try:
        client.request('initialize', {'capabilities': {}})
        for version, (source, message) in enumerate(cases, 1):
            result = subprocess.run(cli, input=source, text=True, capture_output=True, timeout=30)
            error = message not in ('', warning)
            assert result.returncode == (2 if error else 0), (version, result.stderr)
            if message:
                assert result.stderr.count(message) == 1, (version, result.stderr)
                if source.startswith(active):
                    assert '6.4.17' in result.stderr, result.stderr
                    match = re.search(r'Module (M\d+) on line (\d+)', result.stderr)
                    assert match and source.splitlines()[int(match[2])-1].startswith(
                        f'Module {match[1]} '), result.stderr
            else:
                assert not result.stderr, (version, result.stderr)
            if not error:
                again = subprocess.run(cli + ['--check'], input=result.stdout, text=True,
                                       capture_output=True, timeout=30)
                assert again.returncode == 0 and message in again.stderr, again.stderr
            doc = dict(uri=uri, version=version)
            if version == 1:
                client.notify('textDocument/didOpen', dict(textDocument=dict(
                    **doc, languageId='icl', text=source)))
            else:
                client.notify('textDocument/didChange', dict(textDocument=doc,
                              contentChanges=[dict(text=source)]))
            ds = client.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics'
                             and m['params']['uri'] == uri, uri, timeout=30)['params']['diagnostics']
            assert len(ds) == int(bool(message)), ds
            if message:
                assert ds[0]['severity'] == (1 if error else 2) and message in ds[0]['message'], ds
                if source.startswith(active):
                    assert match[0] in ds[0]['message'] and '6.4.17' in ds[0]['message'], ds
                    assert ds[0]['range']['start'] == dict(line=4, character=35), ds
                elif not error:
                    pos = ds[0]['range']['start']
                    assert source.splitlines()[pos['line']][pos['character']:].startswith('Module'), ds
    finally:
        client.stop()
    print('Nested ICL parameters: shared, distinct and deep hierarchies passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--build', type=Path, default=Path('build'))
    main(parser.parse_args().build)
