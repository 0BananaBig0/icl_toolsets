#!/usr/bin/env python3
"""Cross-file strict checks must use the same module definitions as elaboration."""
import json
import re
import unittest

import test_simultaneous_scan_chains as cli


def split_cases(fixtures):
    # One module per file. These examples have no intervening file directives.
    def modules(source):
        return re.split(r'(?<=\})\s*(?=Module )', source.strip())

    keys = """
    S07-CaptureEn-in-normal S07-UpdateEn-in-normal S07-Reset-in-normal
    N12-width N01-direct B03-child S05-replacement S04-input-Reset
    S05-ClockPort S05-ToClockPort E01-child-scanin E01-child-datain E01-child-clock
    E01-child-tck E01-child-shiften E01-child-captureen E01-child-updateen
    E01-child-reset E01-child-tms E01-child-trst N02-cmp B01-boolean N12-negative
    S05-logic N04-logic N13-unsized N03-nested-reg
    S05-input-contiguous S05-output-contiguous N02-pin N02-pout N02-reg-enum
    N02-conflict N14-data-indirect N02-alias-enum N02-alias-state N01-attribute
    H03-tms-in H03-trst-in O04-override-bad R04-duplicate
    """.split()
    controls = {'H03-tms-in': 'H03-tms-in-direct', 'H03-trst-in': 'H03-trst-in-direct',
                'O04-override-bad': 'O04-override-ok', 'R04-duplicate': 'R04-named'}
    for key in keys:
        good = controls.get(key, key + '-ok')
        yield key, modules(fixtures[key]['source']), modules(fixtures[good]['source'])

    cycle = fixtures['I-cycle']['source']
    yield 'I-cycle', modules(cycle), modules(cycle.replace('Instance v Of M { InputPort d = d; }', ''))
    link = fixtures['H16-link-child']['source'].replace('Instance u Of C { InputPort si = d; }',
                                                       'Instance u Of C;')
    yield 'H16-link-child', modules(link), modules(link.replace('Instance t Of Top { InputPort d=a; }', ''))
    named = fixtures['R04-named']['source']
    yield 'S05-link', modules(named.replace('u.f;', 'u.missing;')), modules(named)
    yield from more_cases()


def more_cases():
    # A module defined elsewhere can constrain the type or width of a port
    # even when the external implementation itself is unavailable.
    def external(body):
        return 'Module A { DataInPort d; Instance u Of Missing; ' + body + ' }'

    output = 'DataOutPort y { Source u.p; }'
    for key, first, second in (
            ('S04-input', output, 'Instance v Of Missing { InputPort p=d; }'),
            ('S04-output', 'DataOutPort y { Source u.p[0]; }',
             'Instance v Of Missing { InputPort p[1]=d; }'),
            ('S04-name', 'LogicSignal z { u.p; }', 'Instance v Of Missing { InputPort p=d; }')):
        other = 'Module B { DataInPort d; Instance u Of Missing; ' + second + ' }'
        yield key, [external(first), other], [external(first), other.replace('Port p', 'Port q')]

    # The same member cannot be both an interface and an instance.
    for key, bad, good, target in (
            ('S05-root', 'NameSpace N; NameSpace;', 'NameSpace N;', '::C'),
            ('S05-persistent', 'NameSpace N; Module K { DataInPort d; }',
             'NameSpace n; Module K { DataInPort d; }', 'N::C'),
            ('S05-file', 'UseNameSpace X; UseNameSpace N;', 'UseNameSpace N; UseNameSpace X;', 'N::C'),
            ('S05-clear', 'NameSpace N; UseNameSpace;', 'NameSpace N;', '::C'),
            ('S05-local', 'UseNameSpace X; Module A { UseNameSpace N;',
             'UseNameSpace X; Module A { UseNameSpace Y;', 'N::C'),
            ('S05-restore', 'UseNameSpace X; Module K { DataInPort d; UseNameSpace Y; }',
             'UseNameSpace Y; Module K { DataInPort d; UseNameSpace Y; }', 'X::C')):
        suffix = ' DataInPort d; Instance u Of C { AllowBroadcastOnScanInterface p; } }'
        if key != 'S05-local':
            suffix = ' Module A {' + suffix
        second = 'Module B { DataInPort d; Instance v Of ' + target + '; Alias a=v.p.z; }'
        yield key, [bad + suffix, second], [good + suffix, second]

    first = 'Module A { DataInPort d; Instance u Of C { AllowBroadcastOnScanInterface p; } }'
    second = 'Module B { DataInPort d; Instance v Of C; Alias a=v.p.z; }'
    yield 'S05-case', [first, second], [first, second.replace('v.p', 'v.P')]
    yield 'S05-module', [first, second], [first, second.replace('Of C', 'Of D')]
    first = 'Module A { DataInPort d; Instance u Of C { AllowBroadcastOnScanInterface q; } }'
    second = 'Module B { DataInPort d; Instance v Of C; Alias a=v.q.p; }'
    yield 'S05-interface', [first, second], [first, second.replace('v.q', 'v.r')]

    # An override can invalidate a legal default without making either
    # standalone file invalid.
    for key, default, override, body in (
            ('S06-proc', '"run"', '"bad-name"', 'DataRegister r { WriteCallBack M $P <R>; }'),
            ('S06-space', '"run2"', '"run"," 2"', 'DataRegister r { WriteCallBack M $P; }'),
            ('S06-negative', '3', '2', 'DataRegister r { WriteCallBack M f $P-3; }'),
            ('S01-invert', "1'b1", "1'b0", 'LogicSignal v { ~$P; } ToShiftEnPort t { Source v; }'),
            ('S01-boolean', "1'b0", "1'b1",
             "LogicSignal v { !1'b0 && $P; } ToShiftEnPort t { Source v; }"),
            ('S01-hex-x', "5'b00001", "5'b10001",
             "DataMux x SelectedBy $P { 5'h1X: 1'b1; } ToShiftEnPort t { Source x; }"),
            ('S01-binary-x', "3'b111", "3'b101",
             "DataMux x SelectedBy $P { 3'bx01: 1'b1; } ToShiftEnPort t { Source x; }"),
            ('S01-pad-x', "4'b1110", "4'b1111",
             "DataMux x SelectedBy $P { 4'bx1: 1'b1; } ToShiftEnPort t { Source x; }"),
            ('N06-zero', '2', '1', 'Instance u Of Missing; DataOutPort q[$P-1:0] { Source u.x,0; }'),
            ('N05-bit', '1', '2', 'Instance u Of Missing; DataOutPort q[$P-1:0] { Source u.x[7]; }'),
            ('N05-sum', '4', '3', 'Instance u Of Missing; Alias a[$P-1:0]=u.q[2:1],u.r[4:3];'),
            ('I-logic-infer', '1', '2', 'LogicSignal x { d == $P; }'),
            ('L10-whole', '7', '8', 'Instance v Of N; Alias w[3:0]=v.p,v.r; Alias q[$P-1:0]=v.p,v.r,v.p;'),
            ('L10-remainder', '63', '64', 'Instance v Of N; Alias w[3:0]=v.p,v.r; DataMux y SelectedBy v.p,v.r,v.p {1\'b0,$P:d;}'),
            ('L10-trst', '3', '4', 'Instance v Of N; ToTRSTPort w[$P-1:0] { Source v.p,v.r; } ToTRSTPort q[3:0] { Source v.p,v.p,v.r; }')):
        child = 'Module C { DataInPort d; Parameter P=' + default + '; ' + body + ' }'
        parent = 'Module A { DataInPort d; Instance u Of C { InputPort d=d; Parameter P=%s; } }'
        yield key, [child, parent % override], [child, parent % default]

    for port in ('CaptureEn', 'UpdateEn', 'Reset'):
        child = ("Module C { Parameter P=1'b1; DataInPort d; " + port +
                 'Port r; DataMux m SelectedBy $P { 0:0; 1:r; } To' + port + 'Port z { Source m; } }')
        parent = "Module A { DataInPort d; Instance u Of C { InputPort d=d; Parameter P=1'b0; } }"
        yield 'S07-' + port + '-out-normal', [child, parent], [child, parent.replace("1'b0", "1'b1")]

    for kind, key in [('TMS', 'H03-tms-out'), ('TRST', 'H03-trst-out'), ('Reset', 'S04-output-Reset')]:
        child = 'Module C { DataOutPort p; }'
        parent = ('Module A { DataInPort d; ' + kind + 'Port r; Instance u Of C; To' +
                  kind + 'Port z { Source u.p; } }')
        yield key, [child, parent], [child, parent.replace('Source u.p;', 'Source r;')]

    child = 'Module C { ScanInPort si; ScanOutPort so; DataOutPort p; }'
    parent = ('Module A { ScanInPort i; ScanOutPort o; Instance u Of C { InputPort si=i; } '
              'ScanRegister r { ScanInSource u.p; } }')
    yield 'S04-scan', [child, parent], [child, parent.replace('u.p', 'u.so')]
    parent = ('Module A { ScanInPort i; ScanOutPort o; Instance u Of C { InputPort si=i; } '
              'LogicSignal x { u.so; } }')
    yield 'S04-data', [child, parent], [child, parent.replace('u.so', 'u.p')]
    parent = 'Module A { DataInPort d; Instance u Of C; Alias a=u.v.q; }'
    yield 'S05-descendant', ['Module C { DataOutPort v; }', parent], [
        'Module C { DataOutPort z; Instance v Of Ext; }', parent]
    child = ('Module C { Parameter P=2; DataInPort v[$P-1:0]; ScanInPort si; ScanOutPort so; '
             'ScanRegister r[1:0] { RefEnum E; CaptureSource v; ScanInSource si; } Enum E { IDLE=2\'b0; } }')
    parent = ('Module A { DataInPort d; ScanInPort i; ScanOutPort o; '
              'Instance u Of C { InputPort v=0; InputPort si=i; Parameter P=4; } }')
    # An enum member with the same name takes precedence over the wide signal.
    yield 'N14-signal', [child, parent], [child.replace('IDLE=', 'v='), parent]


def child_control_cases():
    for clause, child_kind, kind in (('6.4.6.14(c)', 'Reset', 'Reset'),
                                     ('6.4.6.14(c)', 'TRST', 'Reset'),
                                     ('6.4.6.22(d)', 'TRST', 'TRST')):
        child = f'Module C {{ Parameter W=2; To{child_kind}Port out[0:$W-1]; }}'
        mid = (f'Module N {{ Parameter K=2; Instance u Of C {{ Parameter W=$K; }} '
               f'To{kind}Port q[1:0]; }}')
        outer = 'Module M { DataInPort p; Instance n Of N { Parameter K=3; } }'
        yield child_kind, clause, 'ambiguous implicit To' + kind, [child, mid, outer], [
            child, mid, outer.replace('K=3', 'K=2')]


def bound_cases():
    # Contradictions that require the instantiated declaration.
    for clause, kind in (('6.4.6.14(c)', 'Reset'), ('6.4.6.16(c)', 'TMS'),
                         ('6.4.6.22(d)', 'TRST')):
        child = (f'Module C {{ Parameter W=2; {kind}Port pin[0:$W-1]; '
                 f'To{kind}Port out[3:2]; }}')
        parent = 'Module M { DataInPort p; Instance u Of C { Parameter W=3; } }'
        yield clause, 'ambiguous implicit To' + kind, [child, parent], [
            child, parent.replace('W=3', 'W=2')]

    child = 'Module C { DataOutPort q; }'
    parent = 'Module M { Instance u Of C; DataOutPort z { Source u.missing; } }'
    yield '6.3.10.5(e)', 'unknown child port missing', [child, parent], [child, parent.replace('missing', 'q')]
    parent = 'Module M { Instance u Of C; DataOutPort z[1:0] { Source u.q; } }'
    yield '6.3.10.2(a)', 'DataOutPort width does not match target', [child, parent], [child, parent.replace('z[1:0]', 'z')]
    first = ('UseNameSpace X; Module A { DataInPort d; '
             'Instance u Of ::C { AllowBroadcastOnScanInterface p; } }')
    second = 'Module B { DataInPort d; Instance v Of C; Alias a=v.p.z; }'
    yield '6.4.4(b)', 'incompatible external member', [first, second], [first, 'UseNameSpace X; ' + second]

    # The override selects the tied-high arm only if the two spellings match.
    for clause, default, selected, pattern in (
            ('6.3.8(e)', "4'h0", "4'ha", "4'hA"),
            ('6.3.8(f)', "3'b111", "3'b101", "3'bX01"),
            ('6.3.8(k)', "4'b0000", "4'b1_101", "4'b1101")):
        child = ('Module C { Parameter P=' + default + '; DataInPort d; DataMux x SelectedBy $P { '
                 + pattern + ": 1'b1; } ToShiftEnPort t { Source x; } }")
        parent = 'Module M { DataInPort d; Instance u Of C { InputPort d=d; Parameter P=%s; } }'
        yield clause, 'ToShiftEnPort tied high', [child, parent % selected], [child, parent % default]

    child = ('Module C { ScanInPort si; ScanOutPort so; SelectPort s[1:0]; '
             'ScanInterface f { Port si; Port so; Port s[1]; DefaultLoadValue 1\'b0; } }')
    parent = ('Module M { DataInPort d; Instance u Of C { InputPort si=d; '
              'AllowBroadcastOnScanInterface f; InputPort s[0]=d; } }')
    yield '6.4.6.11(a)', 'missing InputPort connection for s', [child, parent], [child, parent.replace('s[0]', 's[1]')]

    child = ('Module C { DataInPort d[2:0]; AddressPort a[2:0]; WriteEnPort w; ReadEnPort e; '
             'OneHotDataGroup g[2:0] { DataRegister r[2:0] { AddressValue 1; } } '
             'DataOutPort q[2:0] { Source g; } }')

    def addressed(ports, offset):
        return ('Module M { ' + ports + ' WriteEnPort w; ReadEnPort e; '
                'OneHotDataGroup g[2:0] { Instance u Of C { AddressValue ' + offset +
                '; } } DataOutPort q[2:0] { Source g; } }')

    address = 'DataInPort d[2:0]; AddressPort a[1:0];'
    yield '6.4.7(s)', 'computed address exceeds logical AddressPort width', [child, addressed(address, '3')], [child, addressed(address, '2')]
    ports = 'DataInPort d[2:0]; AddressPort a; AddressPort b;'
    yield '6.4.6.24(a)', 'computed address exceeds logical AddressPort width', [child, addressed(ports, '3')], [child, addressed(ports + ' AddressPort c;', '3')]
    ports = 'DataInPort d; DataInPort e1; AddressPort a[2:0];'
    yield '6.4.6.6(c)', 'register exceeds logical DataInPort width', [child, addressed(ports, '1')], [child, addressed(ports + ' DataInPort e2;', '1')]
    ports = 'DataInPort d[1:0]; AddressPort a[2:0];'
    narrow = addressed(ports, '1')
    yield '6.4.7(v)', 'register exceeds logical DataInPort width', [child, narrow], [child, narrow.replace('Value 1;', 'Value 1; InputPort d[2]=0;')]

    child = ('Module C { Parameter P=0; ScanInPort i[0]; DataInPort i[1]; ScanOutPort o; '
             'SelectPort s; ScanInterface f { Port s; Chain c { Port i[$P]; Port o; DefaultLoadValue 1\'b0; } } }')
    parent = 'Module M { DataInPort d; Instance u Of C { InputPort i=0; Parameter P=1; } }'
    yield '6.4.16(o)', 'chain requires scan ports', [child, parent], [child, parent.replace('P=1', 'P=0')]
    child = ('Module C { Parameter P=0; ScanInPort i; ScanOutPort o; SelectPort s[0]; '
             'DataInPort s[1]; ScanInterface f { Port s[$P]; Port i; Port o; DefaultLoadValue 1\'b0; } }')
    parent = 'Module M { DataInPort d; Instance u Of C { InputPort i=d; InputPort s[1]=d; Parameter P=1; } }'
    yield '6.4.16(e)', 'ScanInterface requires shift or select control', [child, parent], [child, parent.replace('P=1', 'P=0')]
    child = ('Module C { Parameter P=1; ScanInPort i[1:0]; ScanOutPort o[1:0]; SelectPort s; '
             'ScanInterface f { Port s; Chain a { Port i[0]; Port o[0]; DefaultLoadValue 1\'b0; } '
             'Chain b { Port i[$P]; Port o[1]; DefaultLoadValue 1\'b0; } } }')
    parent = 'Module M { DataInPort d; Instance u Of C { InputPort i=0; Parameter P=0; } }'
    yield '6.4.16(q)', 'duplicate chain or interface port', [child, parent], [child, parent.replace('P=0', 'P=1')]

    child = ('Module C { Parameter P=0; ScanInPort i[0]; ScanInPort i[1]; ScanOutPort o[0]; '
             'ScanOutPort o[1]; ShiftEnPort s; ScanInterface f { Port s; Port i[$P:0]; '
             'Port o[$P:0]; DefaultLoadValue 1\'b0; } }')
    parent = 'Module M { DataInPort d; Instance u Of C { InputPort i=0; Parameter P=1; } }'
    yield '6.4.16(k)', 'invalid ScanInterface chain pairing', [child, parent], [child, parent.replace('P=1', 'P=0')]

    child = ('Module C { Parameter P=1; DataInPort d; Instance u Of D { '
             'InputPort i[0]=d; InputPort i[$P]=d; } }')
    parent = 'Module M { DataInPort d; Instance u Of C { InputPort d=d; Parameter P=0; } }'
    yield '6.4.7(p)', 'overlapping InputPort i', [child, parent], [child, parent.replace('P=0', 'P=1')]

    child = 'Module C { DataOutPort p[0] { RefEnum E; } DataOutPort p[1]; Enum E { A=1; } }'
    parent = 'Module M { DataInPort d; Instance u Of C; LogicSignal f { u.p == A; } }'
    yield '6.4.10(k)', 'RefEnum requires a single unranged signal', [child, parent], [child.replace('p[0]', 'p[1:0]').replace('DataOutPort p[1];', ''), parent]
    child = 'Module C { DataInPort d; Instance v Of D; Alias a=v.w.z; }'
    parent = 'Module M { DataInPort d; Instance u Of C { InputPort d=d; } Alias b=u.a; }'
    yield '6.5.2(g)', 'deep hierarchical alias', [child, parent], [child.replace('v.w.z', 'v.z'), parent]

    parent = 'Module M { DataInPort d; Instance u Of C { InputPort i=0; Parameter P=1; } }'
    child = ('Module C { Parameter P=0; ScanInPort i; ScanOutPort o; '
             'SelectPort s[0]; TMSPort s[1]; ShiftEnPort e; '
             'ScanInterface f { Port s[$P]; Port e; Port i; Port o; DefaultLoadValue 1\'b0; } }')
    yield '6.4.16(d)', 'invalid ScanInterface control ShiftEnPort', [child, parent], [child, parent.replace('P=1', 'P=0')]
    child = ('Module C { Parameter P=0; ScanInPort i[0]; ScanInPort i[1]; ScanOutPort o; '
             'SelectPort s[0]; ScanInPort s[1]; ScanInterface f { Port s[$P]; '
             'Chain c { Port i[0]; Port o; DefaultLoadValue 1\'b0; } } }')
    parent2 = parent.replace('InputPort i=0;', 'InputPort i=0; InputPort s[1]=d;')
    yield '6.4.16(l)', 'scan port outside chain', [child, parent2], [child, parent2.replace('P=1', 'P=0')]
    child = ('Module C { Parameter P=0; ScanInPort i; ScanOutPort o[1]; ToSelectPort o[0]; '
             'ShiftEnPort se; ScanInterface f { Port i; Port o[$P]; } }')
    loaded = child.replace('Port o[$P];', "Port o[$P]; DefaultLoadValue 1'b0;")
    yield '6.4.16(b)', 'black-box client requires DefaultLoadValue', [child, parent], [loaded, parent]
    child = ('Module C { Parameter P=1; ScanInPort i; ScanOutPort o[0]; ToSelectPort o[1]; '
             'ShiftEnPort se; ToShiftEnPort t; ScanInterface f { Port i; Port o[$P]; } }')
    parent = parent.replace('P=1', 'P=0')
    host = child.replace('ShiftEnPort se; ', '')
    yield '6.4.16(i)', 'black-box client requires DefaultLoadValue', [child, parent], [host, parent]


def replacement_cases():
    fixtures = json.loads((cli.ROOT / 'tests/cases/ieee1687/validation.json').read_text())
    keys = '''H16-ScanOut I120 I33 H16-ToShiftEn H16-ToCaptureEn H16-ToUpdateEn
              I106 H16-ToReset I135 I57 H16-differential I58 H16-ToTRST I22
              I118 I119 I77 I79 I83 I85 I75 I86 I36 I87 I37 I38 I35 I73 I59
              O01-width-zero O01-truncated O01-literal'''.split()
    # These audit examples originally carried section-level or related tags.
    clauses = {'I83': '6.4.16(n)', 'I85': '6.4.17(d)', 'I75': '6.5.2(b)'}
    for key in keys:
        case = fixtures[key]
        yield clauses.get(key, case['clause']), case['source'], case['compat']
    yield ('6.4.17(b)', fixtures['R06-adjacent']['source'].replace('OFF {', 'ON {')
           .replace('Module T', 'Module M'), 'duplicate AccessLink instruction')
    yield ('6.3.11(b)', 'Module M { DataInPort d; Parameter A = "x"; Parameter B = $A,1\'b1; }',
           'cannot concatenate strings and numbers')
    yield ('6.4.10(g)', "Module M { DataInPort d; LogicSignal l { 1'bx == 1'b1; } }",
           'unknown left operand')


def lexical_cases():
    # Each tuple changes a single lexical feature of a working model.
    model = "Module Chains { DataInPort p; DataOutPort q { Source p; } }"
    child = ('Module M {DataInPort d; DataOutPort o {Source d;}} '
             'Module Chains {DataInPort p; Instance of Of M {InputPort d=p;} '
             'DataOutPort q {Source of.o;} }')
    yield '6.3.3(a)', child, child.replace('of Of', 'of of'), 'expected Of'
    yield '6.3.7(a)', model + '//end\r\n', model + '//end', 'terminating newline'
    attr = model.replace('DataInPort', r'Attribute a="x\\q"; DataInPort')
    yield '6.3.9(a)', attr, attr.replace(r'\\q', r'\q'), 'string escape'
    # Replacing a module supersedes its local constraints, but not its syntax.
    gate = model.replace('DataOutPort', 'LogicSignal g { p; } DataOutPort').replace('Source p;', 'Source g;')
    conditional = gate.replace('{ p; }', '{ p ? p : p; }')
    for replacement in ('', '\n' + model):
        yield '6.4.10(j)', gate + replacement, conditional + replacement, 'Tessent conditional'
    prefix = "Module Old { DataInPort d; Attribute a=8'h /* gap */AA; }\n"
    suffix = 'Module Old { DataInPort d; }\n' + model
    for clause, gap in (('6.3.8(a)', ' '), ('6.3.6(a)', "/* ' */")):
        yield clause, prefix + suffix, prefix.replace("8'", "8" + gap + "'") + suffix, 'adjacent'
    path = 'Module Old { Instance u Of Ext; Alias a=u.p[0+1] /* after */; }\n'
    for bad in ('u.p [0+1]', 'u.p[0 +1]', 'u.p[0+1/* end */]'):
        yield '6.3.10.5(a)', path + suffix, path.replace('u.p[0+1]', bad) + suffix, 'hierarchical'


def comment_cases():
    yield '6.3.7(b)', 'DataInPort /* first\nsecond/ */p; DataOutPort q { Source p; }'
    yield '6.3.7(c)', "DataInPort p; DataOutPort q { Source 1'b/* path/ */1; }"
    yield '6.3.7(d)', 'DataInPort p; DataOutPort q { Source /*// */p; }'


class StrictLibraries(unittest.TestCase):
    setUp = cli.SimultaneousChains.setUp
    run_tool = cli.SimultaneousChains.run_tool

    def test_replaced_local_constraints(self):
        # The active library is checked even when Chains doesn't instantiate M.
        top, old, new = (self.root / name for name in ('top.icl', 'old.icl', 'new.icl'))
        commands = self.root / 'run.pdl'
        top.write_text('Module Chains { DataInPort p; DataOutPort q { Source p; } }')
        commands.write_text('iPDLLevel 1\niWrite p 1; iApply; iRead q 1; iApply\n')
        replacement = 'NameSpace lib; Module M { DataInPort p; }'
        new.write_text(replacement)
        strict = ('--strict-ieee', '--icl')
        sibling = 'NameSpace lib; Module Sibling {DataInPort d;}\n'
        old.write_text(sibling)
        expected = self.run_tool(top, commands, extra=(*strict, old, new))
        flat = self.root / 'debug/Chains.icl'
        original = flat.read_bytes()
        for clause, source, reason in replacement_cases():
            with self.subTest(clause=clause):
                old.write_text(sibling + source)
                for design in (top, flat):
                    message = self.run_tool(design, commands, ok=False, extra=(*strict, new, old))
                    self.assertIn('old.icl:', message)
                    self.assertIn(reason, message)
                    self.assertEqual(expected, (self.root / 'result.pdl').read_bytes())
                    self.assertEqual(original, flat.read_bytes())
                self.assertIn(reason, self.run_tool(top, commands, ok=False, extra=('--icl', old, new)))
                flags = (*strict, old, new)
                self.assertEqual(expected, self.run_tool(top, commands, extra=flags))
                self.assertEqual(expected, self.run_tool(flat, commands, 'flat/out.pdl', extra=flags))
                self.assertEqual(original, (self.root / 'flat/debug/Chains.icl').read_bytes())
                self.assertEqual(expected, self.run_tool(top, self.root / 'result.pdl',
                                                         'again/out.pdl', extra=flags))

    def test_replacement_scope(self):
        top, commands = self.root / 'top.icl', self.root / 'run.pdl'
        commands.write_text('iPDLLevel 1\niWrite p 1; iApply; iRead q 1; iApply\n')
        old = 'Module Chains { DataInPort p; DataOutPort q { Source p; Source p; } }\n'
        new = 'Module Chains { DataInPort p; DataOutPort q { Source p; } }'
        flags = ('--strict-ieee',)
        for prefix, reason in [(old.replace('Source p;', 'Source ;'), 'syntax error'),
                               (old.replace('Source p;', "Source 0'b0;"), 'width must be nonzero'),
                               (old.replace('Source p;', 'ResetValue 0;'), 'not allowed'),
                               ('NameSpace lib;\n' + old + 'NameSpace;\n', 'duplicate Source'),
                               (old + 'Module B { Parameter x=$x; DataInPort p; }\n', 'circular parameter')]:
            with self.subTest(reason=reason):
                top.write_text(prefix + new)
                message = self.run_tool(top, commands, ok=False, extra=flags)
                self.assertIn(reason, message)
        top.write_text(old + new)
        self.assertIn(b'iRead q 0b1', self.run_tool(top, commands, extra=flags))

    def test_generic_link_escape(self):
        top, library = self.root / 'top.icl', self.root / 'link.icl'
        commands = self.root / 'run.pdl'
        top.write_text('Module Chains { DataInPort p; }')
        commands.write_text('iPDLLevel 1\niWrite p 1; iApply\n')
        flags = ('--strict-ieee', '--icl', library)
        valid = r'Module Lib { DataInPort p; AccessLink l Of Foo { { "a\\q" } } }'
        library.write_text(valid)
        expected = self.run_tool(top, commands, extra=flags)
        flat = self.root / 'debug/Chains.icl'
        original = flat.read_bytes()
        self.assertEqual(expected, self.run_tool(flat, commands, 'flat/out.pdl', extra=flags))
        self.assertEqual(original, (self.root / 'flat/debug/Chains.icl').read_bytes())
        self.assertEqual(expected, self.run_tool(top, self.root / 'result.pdl', 'again/out.pdl', extra=flags))
        library.write_text(valid.replace(r'\\q', r'\q'))
        compat = self.run_tool(top, commands, 'compat/out.pdl', extra=('--icl', library))
        self.assertEqual(expected, cli.strict_pattern(compat))
        for design in (top, flat):
            message = self.run_tool(design, commands, ok=False, extra=flags)
            self.assertIn('link.icl:1:', message)
            self.assertIn('string escape', message)
            self.assertEqual(expected, (self.root / 'result.pdl').read_bytes())
            self.assertEqual(original, flat.read_bytes())

    def test_strict_tokens(self):
        top, commands = self.root / 'top.icl', self.root / 'run.pdl'
        commands.write_text('iPDLLevel 1\niWrite p 1; iApply; iRead q 1; iApply\n')
        flags = ('--strict-ieee',)
        for clause, good, bad, reason in lexical_cases():
            with self.subTest(clause=clause):
                top.write_text(good)
                expected = self.run_tool(top, commands, extra=flags)
                self.assertIn(b'iRead q 0b1', expected)
                flat = self.root / 'debug/Chains.icl'
                original = flat.read_bytes()
                self.assertEqual(expected, self.run_tool(flat, commands, 'flat/out.pdl', extra=flags))
                self.assertEqual(original, (self.root / 'flat/debug/Chains.icl').read_bytes())
                self.assertEqual(expected, self.run_tool(top, self.root / 'result.pdl',
                                                         'again/out.pdl', extra=flags))
                top.write_text(bad)
                self.assertEqual(expected, cli.strict_pattern(self.run_tool(top, commands, 'compat/out.pdl')))
                message = self.run_tool(top, commands, ok=False, extra=flags)
                self.assertIn(reason, message)
                self.assertEqual(expected, (self.root / 'result.pdl').read_bytes())
                self.assertEqual(original, flat.read_bytes())

    def test_block_comment_boundary(self):
        top, commands = self.root / 'top.icl', self.root / 'run.pdl'
        commands.write_text('iPDLLevel 1\niWrite p 1; iApply; iRead q 1; iApply\n')
        for clause, body in comment_cases():
            for flags in [(), ('--strict-ieee',)]:
                with self.subTest(clause=clause, flags=flags):
                    source = 'Module Chains { ' + body + ' }'
                    top.write_text(source)
                    expected = self.run_tool(top, commands, extra=flags)
                    flat = self.root / 'debug/Chains.icl'
                    original = flat.read_bytes()
                    top.write_text(source.replace('/ */', '/* */'))
                    self.assertIn('nested block', self.run_tool(top, commands, ok=False, extra=flags))
                    top.write_text(source.replace('/ */', '/*/'))
                    self.assertEqual(expected, self.run_tool(top, commands, extra=flags))
                    self.assertEqual(original, flat.read_bytes())
                    self.assertEqual(expected, self.run_tool(flat, commands, 'flat/out.pdl', extra=flags))
                    self.assertEqual(original, (self.root / 'flat/debug/Chains.icl').read_bytes())
                    self.assertEqual(expected, self.run_tool(top, self.root / 'result.pdl',
                                                             'again/out.pdl', extra=flags))

    def test_split(self):
        fixtures = json.loads((cli.ROOT / 'tests/cases/ieee1687/validation.json').read_text())
        # These variants provide a concrete declaration for an external name.
        reasons = {'S04-output-Reset': 'ToResetPort data source requires a DataMux',
                   'S04-scan': 'invalid ScanInSource signal',
                   'S04-data': 'invalid ScanOutPort source for LogicSignal',
                   'S05-descendant': 'undefined instance v',
                   'S05-link': 'invalid AccessLink interface or chain count'}
        cases = [(key, fixtures[key]['clause'], reasons.get(key, fixtures[key]['strict']), bad, good)
                 for key, bad, good in split_cases(fixtures)]
        cases.extend((clause, clause, reason, bad, good)
                     for clause, reason, bad, good in bound_cases())
        self.assertEqual(len(cases), len({case[1] for case in cases}))
        self.check_split(cases)

    def test_split_child_controls(self):
        self.check_split(child_control_cases())

    def test_ir_selector_replacement(self):
        fixtures = json.loads((cli.ROOT / 'tests/cases/ieee1687/validation.json').read_text())
        good = fixtures['D09']['source']
        cases = []
        for key in ('D09-mixed', 'D09-reversed'):
            case = fixtures[key]
            bad = case['source']
            cases.append((key, case['clause'], case['strict'], [good, bad], [bad, good]))
        self.check_split(cases)

    def check_split(self, cases):
        top = self.root / 'top.icl'
        top.write_text('Module Chains { DataInPort p; DataOutPort q { Source p; } }')
        commands = self.root / 'actions.pdl'
        commands.write_text('iPDLLevel 1\niWrite p 1; iApply; iRead q 1; iApply\n')
        output, flat = self.root / 'result.pdl', self.root / 'debug/Chains.icl'
        expected = self.run_tool(top, commands, extra=('--strict-ieee',))
        self.assertIn(b'iRead q 0b1', expected)
        for key, clause, reason, bad, good in cases:
            with self.subTest(key=key, clause=clause):
                self.assertEqual(len(good), len(bad))
                self.assertGreater(len(bad), 1)
                libs = [self.root / f'lib{i}.icl' for i in range(len(bad))]
                strict = ('--strict-ieee', '--icl', *libs)
                for path, source in zip(libs, good):
                    path.write_text(source)
                self.assertEqual(expected, self.run_tool(top, commands, extra=strict))
                original = flat.read_bytes()
                self.assertEqual(expected, self.run_tool(flat, commands, 'flat/out.pdl', extra=strict))
                self.assertEqual(original, (self.root / 'flat/debug/Chains.icl').read_bytes())
                self.assertEqual(expected, self.run_tool(top, output, 'replay/out.pdl', extra=strict))

                for path, source in zip(libs, bad):
                    path.write_text(source)
                compat = self.run_tool(top, commands, 'bad/out.pdl', extra=('--icl', *libs))
                self.assertEqual(expected, cli.strict_pattern(compat))
                protected = (self.root / 'bad/out.pdl', self.root / 'bad/debug/Chains.icl')
                for artifact in protected:
                    artifact.write_bytes(b'keep')
                for design in (top, flat):
                    error = self.run_tool(design, commands, 'bad/out.pdl', ok=False, extra=strict)
                    self.assertRegex(error, r'lib\d+\.icl:\d+:\d+:')
                    self.assertIn(reason, error)
                    for artifact in protected:
                        self.assertEqual(artifact.read_bytes(), b'keep')

    def test_replacement_and_location(self):
        top = self.root / 'top.icl'
        top.write_text('Module Chains { DataInPort p; Instance u Of Child { InputPort d=p; } '
                       'DataOutPort q { Source u.o; } }')
        lib = self.root / 'lib.icl'
        lib.write_text('Module Sibling { DataInPort d; }\n'
                       '  Module Child { DataInPort d; DataOutPort o { Source missing; } }')
        replacement = self.root / 'replace.icl'
        replacement.write_text('Module Child { DataInPort d; DataOutPort o { Source d; } } '
                               'Module Other { DataInPort d; }')
        commands = self.root / 'actions.pdl'
        commands.write_text('iPDLLevel 1\niWrite p 1; iApply; iRead q 1; iApply\n')
        strict = ('--strict-ieee', '--icl', lib, replacement)
        result = self.run_tool(top, commands, extra=strict)
        self.assertIn(b'iRead q 0b1', result)
        flat = self.root / 'debug/Chains.icl'
        self.assertEqual(result, self.run_tool(flat, commands, 'flat/out.pdl', extra=strict))
        self.assertEqual(flat.read_bytes(), (self.root / 'flat/debug/Chains.icl').read_bytes())
        self.assertEqual(result, self.run_tool(top, self.root / 'result.pdl', 'again/out.pdl', extra=strict))
        error = self.run_tool(flat, commands, 'reverse/out.pdl', ok=False,
                              extra=('--strict-ieee', '--icl', replacement, lib))
        self.assertIn('lib.icl:2:55: undefined signal', error)

    def test_replaced_top_in_only_library(self):
        library = self.root / 'library.icl'
        library.write_text('Module Chains { DataOutPort z { Source missing; } } '
                           'Module Other { DataInPort p; }')
        top = self.root / 'top.icl'
        top.write_text('Module Chains { DataInPort p; DataOutPort q { Source p; } }')
        commands = self.root / 'actions.pdl'
        commands.write_text('iPDLLevel 1\niWrite p 1; iApply; iRead q 1; iApply\n')
        strict = ('--strict-ieee', '--icl', top)
        result = self.run_tool(library, commands, extra=strict)
        flat = self.root / 'debug/Chains.icl'
        self.assertEqual(result, self.run_tool(library, commands, 'flat/out.pdl',
                                               extra=('--strict-ieee', '--icl', flat)))
        self.assertEqual(flat.read_bytes(), (self.root / 'flat/debug/Chains.icl').read_bytes())
        self.assertEqual(result, self.run_tool(library, self.root / 'result.pdl',
                                               'again/out.pdl', extra=strict))


if __name__ == '__main__':
    unittest.main()
