"""Exercise parameter sharing and resource diagnostics in strict ICL."""
import argparse
from itertools import product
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


def repeated_mux_codes(n):
    # Each comparison can traverse all n bits before reaching the mismatch.
    return (f"Module M {{ DataInPort d; Parameter P={n}'b{'10' * (n // 2)}; "
            f"Parameter Q={n}'b00{'10' * (n // 2 - 1)}; "
            "DataMux x SelectedBy $P { " + " | ".join(["$Q"] * n) +
            ": 1'b0; 1: 1'b0; } ToShiftEnPort t { Source x; } }\n")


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


def inverted_prefixes(depth):
    # Each index uses the full prior suffix. Its complement remains one.
    lines = [f"Module M {{ Parameter A0=129'd{(1 << 129) - 2};"]
    for i in range(1, depth + 1):
        lines.append(f"Parameter A{i}=1'b1,$A{i-1}; Parameter B{i}=~$A{i};")
        lines.append(f"DataInPort d{i}[$B{i}];")
    lines.append(f"DataOutPort q {{ Source d{depth}[1]; }} }}")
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


def inherited_patterns(depth, register=False, alias_reset=False):
    width = (2 * (1 << depth) + 4) * ((1 << depth) + 1)
    bus = f'[{width-1}:0]'
    ports = f"DataInPort d{bus}; Parameter V={width}'b0; Parameter W={width}'b0;"
    checks = (f'DataRegister r{bus} {{ ResetValue $V; DefaultLoadValue $W; }}'
              if register else f'Alias a{bus}=d {{ iApplyEndState $V; }} '
                               f'Alias b{bus}=d {{ iApplyEndState $W; }}')
    if alias_reset:
        checks = (f'DataRegister r{bus} {{ ResetValue $V; }} '
                  f'Alias a{bus}=r {{ iApplyEndState $W; }}')
    top = equivalent_periods(depth)
    top = top[top.index('Module T'):top.index('Instance l')]
    top = top.replace('DataInPort d;', f'DataInPort d{bus};')
    return (f'Module C {{ {ports} {checks} }}\n'
            f'Module Mid {{ {ports} Instance m Of C {{ InputPort d=d; '
            'Parameter V=$V; Parameter W=$W; } }\n' + top +
            f'Instance t Of Mid {{ InputPort d=d; Parameter V=$A{depth},$A0; '
            f'Parameter W=$B{depth},$B1; }} }}\n')


def sparse_patterns(depth, same, scale=1, partial=False, tail=False):
    # Only the last bit of each period is known. The first joint known
    # position is the last bit of the entire register.
    p = (1 << depth) + 1
    q = p + 1
    lines = [f"Module T {{ DataInPort d; Parameter A0=1'b0,{scale*p-1}'bX;",
             f"Parameter B0=1'b{0 if same else 1},{scale*q-1}'bX;"]
    for i in range(depth):
        lines.append(f'Parameter A{i+1}=$A{i},$A{i}; Parameter B{i+1}=$B{i},$B{i};')
    width = scale*p*q
    reset, load = f'$A{depth},$A1', f'$B{depth},$B0'
    if partial:
        # Drop a period of A. The final coincidence no longer occurs.
        width -= scale*p
        reset, load = f'$A{depth},$A0', f"{scale}'bX,$B{depth}"
    if tail:
        width += 1
        reset += ",1'b0"
        load += ",1'b0"
    lines.append(f'DataRegister r[{width-1}:0] {{ ResetValue {reset}; '
                 f'DefaultLoadValue {load}; }} }}')
    return '\n'.join(lines) + '\n'


def small_patterns():
    # Expand the six bits independently of the compressed comparison.
    for digits in product('01X', repeat=5):
        a, b = ''.join(digits[:2]), ''.join(digits[2:])
        conflict = any(x != y and 'X' not in (x, y) for x, y in zip(a*3, b*2))
        source = (f"Module T {{ DataInPort d; Parameter A=2'b{a}; Parameter B=3'b{b}; "
                  "DataRegister r[5:0] { ResetValue $A,$A,$A; DefaultLoadValue $B,$B; } }\n")
        yield source, 'DefaultLoadValue conflicts with ResetValue' if conflict else ''


def logic_limit(lhs, rhs='0', high=0):
    return ("Module Leaf { DataInPort d; Instance u Of Missing {} Parameter P=0; "
            f"LogicSignal b {{ {lhs} == {rhs}; }} }}\n"
            "Module Mid { DataInPort d; Parameter P=0; "
            "Instance i Of Leaf { Parameter P=$P; InputPort d=d; } }\n"
            f"Module Root {{ DataInPort d; Instance m Of Mid {{ Parameter P={high}; "
            "InputPort d=d; } }\n")


def shared_aliases(depth, writers):
    lines = ["Module W { ScanInPort si; ScanOutPort so;",
             "ScanRegister s[1:0] { ScanInSource si; }", "Alias a0[1:0]=s;"]
    lines.extend(f"Alias a{i}[1:0]=a{i-1};" for i in range(1, depth + 1))
    lines.append(f"ScanRegister tap {{ ScanInSource a{depth}[0]; }}")
    lines.extend(f"DataRegister w{i}[1:0] {{ WriteDataSource a{depth}; }}"
                 for i in range(writers))
    return '\n'.join(lines + ["}"])


def forwarded_outputs(depth, readers):
    lines = ["Module M0 { DataOutPort q[0] { Enable 1; } DataOutPort q[1]; }"]
    lines.extend(f"Module M{i} {{ Instance v Of M{i-1}; "
                 "DataOutPort q[1:0] { Source v.q[1],v.q[0]; } }"
                 for i in range(1, depth + 1))
    lines.append(f"Module Top {{ DataInPort d; Instance u Of M{depth};")
    lines.extend(f"OneHotDataGroup g{i} {{ Port u.q[0]; }}" for i in range(readers))
    return '\n'.join(lines + ["}"])


def moving_outputs(count):
    # Either external port can absorb the spare width. The widest valid
    # prefix ends at the first enabled bit when every spare bit goes to p.
    terms = ','.join(f'v.q[{i % 2}]' for i in range(count))
    end = 2 * count + 1
    lines = ["Module Leaf { DataOutPort q[0] { Enable 1; } DataOutPort q[1]; }",
             "Module Wrap { Instance v Of Leaf; Instance ext Of Missing;",
             f"DataOutPort z[0:{end}] {{ Source ext.p,{terms},ext.r; }} }}",
             "Module Top { DataInPort d; Instance u Of Wrap;",
             f"OneHotDataGroup tail {{ Port u.z[{end}]; }}"]
    lines.extend(f"OneHotDataGroup g{i}[0:{i}] {{ Port u.z[0:{i}]; }}"
                 for i in range(count + 2))
    return '\n'.join(lines + ["}"])


def address_groups(count, grow=False):
    lines = ['Module M { DataInPort d; AddressPort a[31:0];']
    for i in range(count):
        source = f'Port g{i-1};' if i else ''
        reg = f'DataRegister r{i} {{ AddressValue {i}; }}' if grow or not i else ''
        lines.append(f'OneHotDataGroup g{i} {{ {source} {reg} }}')
    return '\n'.join(lines + ['}'])


def wide_addresses(count):
    low = '01' * 2000
    lines = ['Module M { DataInPort d; AddressPort a[4000:0]; OneHotDataGroup g0 {',
             f"DataRegister x {{ AddressValue 4001'b0{low}; }}",
             f"DataRegister y {{ AddressValue 4001'b1{low}; }} }}"]
    lines.extend(f'OneHotDataGroup g{i} {{ Port g{i-1}; }}' for i in range(1, count + 1))
    return '\n'.join(lines + ['}'])


def disjoint_addresses(count, shared):
    low = '01' * 1000
    lines = ['Module M { DataInPort d; AddressPort a[2015:0];',
             f"Parameter P=2000'b{low}; Parameter A=2001'b0{low}; Parameter B=2001'b1{low};"]
    for i in range(count):
        value = f"16'd{i},$P" if shared else ('$B' if i else '$A')
        lines.append(f'Parameter V{i}={value}; OneHotDataGroup g{i} {{ '
                     f'DataRegister r{i} {{ AddressValue $V{i}; }} }}')
    return '\n'.join(lines + ['}'])


def repeated_address(depth):
    ports = f'DataInPort d; AddressPort a[{(2 << depth) - 1}:0];'
    lines = [f"Module Leaf {{ {ports} Parameter V0=2'b10;"]
    lines.extend(f'Parameter V{i}=$V{i-1},$V{i-1};' for i in range(1, depth + 1))
    lines.extend([f'OneHotDataGroup g {{ DataRegister r {{ AddressValue $V{depth}; }} }}',
                  'DataOutPort q { Source g; } }',
                  f'Module Top {{ {ports} OneHotDataGroup g {{',
                  'Instance i Of Leaf { AddressValue 1; } } }'])
    return '\n'.join(lines)


def shared_addresses(depth):
    lines = []
    for i in range(depth + 1):
        lines.append(f'Module L{i} {{ DataInPort d; AddressPort a[31:0]; OneHotDataGroup g {{')
        if i:
            lines.extend(f'Instance i{bit} Of L{i-1} {{ AddressValue {bit << (i-1)}; }}'
                         for bit in (0, 1))
        else:
            lines.append('DataRegister r { AddressValue 0; }')
        lines.append('} DataOutPort q { Source g; } }')
    return '\n'.join(lines)


def shift_fanout(depth):
    # Unrelated data may differ on every path to the same low shift input.
    ports = "".join(f"InputPort d{i}=d;" for i in range(depth))
    lines = ["Module A {DataInPort d; Instance a Of T0 {InputPort s=1'b0;}",
             f"Instance z Of T{depth} {{InputPort s=1'b1; {ports}}}}}"]
    for i in range(depth + 1):
        lines.append(f"Module T{i} {{ShiftEnPort s;")
        lines.extend(f"DataInPort d{j};" for j in range(i))
        if i == depth:
            lines.append("ToShiftEnPort t {Source s;}")
        else:
            for bit in (0, 1):
                lines.append(f"Instance c{bit} Of T{i+1} {{InputPort s=s;")
                lines.extend(f"InputPort d{j}=d{j};" for j in range(i))
                lines.append(f"InputPort d{i}=1'b{bit};}}")
        lines.append("}")
    return "\n".join(lines) + "\n"


def shift_siblings():
    # Many distinct inputs at one depth must not hide a direct sibling.
    lines = ["Module B {ShiftEnPort x; ToShiftEnPort t {Source x;}}",
             "Module M {ShiftEnPort s;"]
    lines.extend(f"DataInPort d{i};" for i in range(8))
    lines.extend(f"Instance c{i} Of B {{InputPort x=s;}}" for i in range(2000))
    lines.append("} Module Chains {DataInPort d;")
    for i in range(100):
        lines.append(f"Instance a{i} Of M {{InputPort s=1'b0;")
        lines.extend(f"InputPort d{j}=1'b{(i >> j) & 1};" for j in range(8))
        lines.append("}")
    lines.append("Instance z Of B {InputPort x=1'b1;}}")
    return "\n".join(lines) + "\n"


def main(build):
    flags = ['--strict-ieee']
    cli = [build / 'icl-format', *flags]
    client = Client(build / 'icl-lsp', args=flags)
    uri = 'file:///nested-bindings.icl'
    warning = 'nested parameter checks incomplete'
    limited = 'register load and reset checks incomplete'
    addresses = 'group address checks incomplete'
    fixtures = Path(__file__).resolve().parents[2] / 'cases/ieee1687/validation.json'
    inputs = json.loads(fixtures.read_text())
    active = inputs['R06-adjacent']['source']
    split_scan = inputs['O05-scan']['source'].replace(
        'AddressPort a[2:0];', 'AddressPort a[2:1]; AddressPort a[0];', 1)
    reset_x = inherited_patterns(25, register=True).replace("2'b10", "2'b1X")
    load_x = inherited_patterns(25, register=True).replace("4'b1010", "4'b1X10")
    alias_x = inherited_patterns(25, alias_reset=True).replace("2'b10", "2'b1X")
    doubled = 'u.r[$P:0],u.r[$P:0]'
    shared = shared_aliases(5000, 1000)
    forwarded = forwarded_outputs(2000, 1000)
    moving = moving_outputs(4096)
    fanout = ("Module A {DataInPort d; Instance a Of T0 {InputPort s=1'b0;} "
              "Instance z Of T16 {InputPort s=1'b1;}}\n")
    for i in range(16):
        fanout += (f"Module T{i} {{ShiftEnPort s; Instance a Of T{i+1} {{InputPort s=s;}} "
                   f"Instance b Of T{i+1} {{InputPort s=s;}}}}\n")
    fanout += "Module T16 {ShiftEnPort s; ToShiftEnPort t {Source s;}}\n"
    cases = [(fanout, 'ToShiftEnPort tied high'),
             (fanout.replace("1'b1", "1'b0"), ''),
             (shift_fanout(12), 'ToShiftEnPort tied high'),
             (shift_fanout(12).replace("s=1'b1", "s=1'b0"), ''),
             (shift_siblings(), 'ToShiftEnPort tied high'),
             (shift_siblings().replace("x=1'b1", "x=1'b0"), ''),
             (address_groups(600, grow=True), addresses),
             (address_groups(100, grow=True), ''),
             (address_groups(5000), ''),
             (split_scan, ''),
             (split_scan.replace('InputPort a=addr;', 'InputPort a=a;'), 'duplicate AddressValue'),
             (wide_addresses(500), ''),
             (disjoint_addresses(200, True), ''),
             (disjoint_addresses(500, False), ''),
             (wide_addresses(2).replace("4001'b1", "4001'b0"), 'duplicate AddressValue'),
             (repeated_address(6), ''),
             (repeated_address(25), addresses),
             (active + repeated_address(25), addresses),
             (shared_addresses(6), ''),
             (shared_addresses(20), addresses),
             (shared, ''),
             (forwarded, ''),
             (forwarded.replace('u.q[0]', 'u.q[1]', 1), 'group port lacks Enable'),
             (moving, ''),
             (moving.replace('[0:4097]', '[0:4098]'), 'group port lacks Enable'),
             (shared.replace('a5000[0]', 'a5000[1]'), 'rightmost ScanRegister bit'),
             (shared.replace('a5000;', 'tap,a5000[0];', 1), 'WriteDataSource requires'),
             (hierarchy(20, distinct=True), warning),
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
             # A literal and the inverse of its complement must share a
             # binding even when only one has a cached integer magnitude.
             (repeated_literals("129'h10000000000000000",
                                "~129'h1fffffffffffffffeffffffffffffffff",
                                top_width=1), 'truncates significant bits'),
             (repeated_literals("129'h1", "~129'h1" + "f" * 31 + "e"), ''),
             (repeated_literals("129'h1", "~129'h1" + "f" * 31 + "d"), warning),
             (repeated_literals("129'h1", "129'h1" + "0" * 31 + "1"), warning),
             (repeated_literals("129'h1", "129'hX" + "0" * 31 + "1"), warning),
             (repeated_literals("2'h// ignore the leading X\nX_3", "2'b11",
                                top_width=1), 'truncates significant bits'),
             (inverted_prefixes(8192), ''),
             (equivalent_periods(25), ''),
             (equivalent_periods(25, short=True), ''),
             (equivalent_periods(25, short=True, reverse=True), ''),
             (inherited_patterns(25), ''),
             (inherited_patterns(25, register=True), ''),
             (reset_x.replace("$Y24,$X0", "$Y24,2'b10"), ''),
             (load_x.replace("$X25,$Y0", "$X25,4'b1010"), ''),
             (reset_x.replace("4'b1010", "4'b1X1X"), ''),
             (alias_x.replace("$Y24,$X0", "$Y24,2'b10"),
              'alias end state requires a known register reset'),
             (sparse_patterns(25, True), ''),
             (sparse_patterns(25, False), 'DefaultLoadValue conflicts with ResetValue'),
             (sparse_patterns(25, False, 64), 'DefaultLoadValue conflicts with ResetValue'),
             (sparse_patterns(25, False, tail=True), 'DefaultLoadValue conflicts with ResetValue'),
             (sparse_patterns(25, True, partial=True), ''),
             (sparse_patterns(5, False, partial=True), ''),
             (sparse_patterns(25, False, partial=True), limited),
             (active + sparse_patterns(25, False, partial=True), limited),
             (sparse_patterns(25, False, partial=True) + hierarchy(2, value=0),
              'positive integer width'),
             (sparse_patterns(25, False, partial=True) +
              "Module U { DataInPort d; DataRegister r[1:0] { "
              "ResetValue 2'bX1; DefaultLoadValue 2'bX0; } }",
              'DefaultLoadValue conflicts with ResetValue'),
             (logic_limit(doubled, high=(1 << 63)-1), 'logic width overflow'),
             (logic_limit(doubled, high=(1 << 63)-2), ''),
             (logic_limit('$P'), 'cannot infer unsized operand widths'),
             (logic_limit('$P', "1'b0"), ''),
             (repeated_mux_codes(20000), ''),
             (hierarchy(1024), ''),
             (hierarchy(32, value=2), ''),
             (hierarchy(32, value=0), 'positive integer width')]
    # Forward an unsized decimal beyond the cached magnitude into two
    # differently sized reset targets. The high bit must survive binding.
    for width in (128, 129):
        source = (f"Module Leaf {{ Parameter V=0; DataInPort d; "
                  f"DataRegister r[{width - 1}:0] {{ ResetValue $V; }} }}\n"
                  "Module Top { DataInPort d; Instance u Of Leaf { InputPort d=d; "
                  f"Parameter V={1 << 128}; }} }}\n")
        cases.append((source, 'truncates significant bits' if width == 128 else ''))
    cases.extend(small_patterns())
    try:
        client.request('initialize', {'capabilities': {}})
        for version, (source, message) in enumerate(cases, 1):
            result = subprocess.run(cli, input=source, text=True, capture_output=True, timeout=30)
            error = message not in ('', warning, limited, addresses)
            assert result.returncode == (2 if error else 0), (version, result.stderr)
            if message:
                assert result.stderr.count(message) == 1, (version, result.stderr)
                if source.startswith(active):
                    assert '6.4.17' in result.stderr, result.stderr
                    if message == warning:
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
                    assert '6.4.17' in ds[0]['message'], ds
                    if message == warning:
                        assert match[0] in ds[0]['message'], ds
                    assert ds[0]['range']['start'] == dict(line=4, character=35), ds
                elif not error:
                    pos = ds[0]['range']['start']
                    token = {warning: 'Module', addresses: 'OneHotDataGroup',
                             limited: 'DefaultLoadValue'}[message]
                    assert source.splitlines()[pos['line']][pos['character']:].startswith(token), ds
    finally:
        client.stop()
    print('Nested ICL parameters: shared, distinct and deep hierarchies passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--build', type=Path, default=Path('build'))
    main(parser.parse_args().build)
