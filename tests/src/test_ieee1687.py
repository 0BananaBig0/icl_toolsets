"""Exercise each IEEE fixture through both CLI and live buffer paths."""
import argparse
import csv
import json
import re
from pathlib import Path
import subprocess
import sys
import tempfile

TESTS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TESTS))
from lsp_test import Client

FIXTURES = TESTS / 'cases/ieee1687'


def run(command, source):
    # Compare exact line endings with the LSP, including CR in grouped data.
    result = subprocess.run(command, input=source.encode(), capture_output=True, timeout=10)
    result.stdout = result.stdout.decode()
    result.stderr = result.stderr.decode()
    return result


def check(case, strict, build, client, uri, version):
    error = case['strict' if strict else 'compat']
    source = case['source']
    cli = [build / (case['language'] + '-format')]
    if strict:
        cli.append('--strict-ieee')
    result = run(cli, source)
    assert result.returncode == (2 if error else 0), (result.returncode, result.stderr, error)
    if error:
        assert not result.stdout and error.lower() in result.stderr.lower(), (result.stderr, error)
    else:
        again = run(cli, result.stdout)
        assert not again.returncode and result.stdout == again.stdout, (result.stdout, again)
        if case.get('ast'):
            ast = run(cli + ['--ast'], result.stdout)
            assert ast.returncode == 0 and ast.stdout.split() == case['ast'], ast
    doc = dict(uri=uri, version=version)
    if version == 1:
        client.notify('textDocument/didOpen', dict(textDocument=dict(
            **doc, languageId=case['language'], text=source)))
    else:
        client.notify('textDocument/didChange', dict(textDocument=doc, contentChanges=[dict(text=source)]))
    diagnostics = client.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics'
                              and m['params']['uri'] == uri, uri)['params']['diagnostics']
    edits = client.request('textDocument/formatting', dict(textDocument=dict(uri=uri),
                           options=dict(tabSize=2, insertSpaces=True)))['result']
    if error:
        assert not edits and len(diagnostics) == 1, (diagnostics, edits)
        msg = diagnostics[0]['message']
        assert error.lower() in msg.lower() and msg in result.stderr, (msg, result.stderr)
        if case.get('position'):
            start = diagnostics[0]['range']['start']
            assert [start['line'], start['character']] == case['position'], start
    else:
        if case.get('warning'):
            assert len(diagnostics) == 1 and diagnostics[0]['severity'] == 2, diagnostics
            warning = diagnostics[0]
            line, character = case.get('warning_position') or case['position']
            end = character + case.get('warning_length', 1)
            assert warning['range'] == dict(start=dict(line=line, character=character),
                                            end=dict(line=line, character=end)), warning
            assert case['warning'] in warning['message'], warning
            for attempt in (result, again, run(cli + ['--check'], result.stdout)):
                assert not attempt.returncode and attempt.stderr.count('warning:') == 1, attempt
                assert warning['message'] in attempt.stderr, attempt.stderr
        else:
            assert not diagnostics, diagnostics
        assert (edits[0]['newText'] if edits else source) == result.stdout, edits


def profile(build, language, folder, cases):
    cli, server = [build / (language + '-' + suffix) for suffix in ('format', 'lsp')]
    for binary in (cli, server):
        assert '--strict-ieee' in run([binary, '--help'], '').stdout, binary
    command = [cli, '--strict-ieee']
    source = cases['I-of' if language == 'icl' else 'P-header']['source']
    formatted = run(command, source)
    assert formatted.returncode == 0 and formatted.stdout != source, formatted
    assert run(command + ['--check'], source).returncode == 1
    assert run(command + ['--check'], formatted.stdout).returncode == 0
    assert run(command + ['--ast'], source).returncode == 0
    bad = cases['I142' if language == 'icl' else 'P02']['source']
    rejected = run(command + ['--ast'], bad)
    assert rejected.returncode == 2 and not rejected.stdout, rejected
    path = folder / ('invalid.' + language)
    path.write_text(bad)
    assert run(command + ['-w', path], '').returncode == 2 and path.read_text() == bad


def replacements(cases):
    # 6.4.5(a) replaces a definition within its namespace. Keep the same
    # defect active by swapping the order or changing only the namespace.
    keys = """H16-ScanOut I120 I33 H16-ToShiftEn H16-ToCaptureEn H16-ToUpdateEn
              I106 H16-ToReset I135 I57 H16-differential I58 H16-ToTRST I22
              I118 I119 I77 I79 I83 I85 I75 I86 I36 I87 I37 I38 I35
              R01-outer-default I73 I59 I12 I47 I92 O01-width-zero O01-truncated
              O01-literal"""
    examples = {k: (cases[k]['source'], cases[k]['strict']) for k in keys.split()}
    link = cases['R06-adjacent']['source'].replace('mode[6]', 'mode[5]')
    examples['instruction'] = (link.replace('OFF {', 'ON {'), 'duplicate AccessLink instruction')
    for key, item in [('enum', 'Enum E { V = 1,0; }'),
                      ('end-state', 'Alias a[1:0] = d { iApplyEndState 0,1; }'),
                      ('selector', 'DataMux out SelectedBy d { 0,1: d[0]; }')]:
        examples[key] = ('Module M { DataInPort d[1:0]; ' + item + ' }', 'multiple unsized numbers')
    for kind, value, error in [('string', '"s"', 'cannot concatenate'),
                               ('unsized', '0', 'unsized number in concatenation')]:
        examples[kind] = (f"Module M {{ DataInPort p; Parameter A={value}; Parameter B=$A,1'b1; }}",
                          error)
    for key, (source, error) in examples.items():
        module = source.split()[1]
        new = f'Module {module} {{ DataInPort pin; }}\n'
        for variant, text, expected in [('overwritten', source + new, None),
                                        ('last', new + source, error),
                                        ('distinct', source + 'NameSpace other; ' + new, error)]:
            yield key + '-' + variant, dict(language='icl', source=text, strict=expected)
    for key in ('I142', 'H16-missing-end', 'I45', 'O01-width-invalid'):
        source = cases[key]['source']
        yield key, dict(language='icl', strict=cases[key]['strict'],
                        source=source + f'Module {source.split()[1]} {{ DataInPort pin; }}')


def strict_buffers(client, language, folder, cases, build):
    # A corrected buffer must clear the diagnostic, including UTF-16 offsets.
    uri = (folder / ('corrected.' + language)).as_uri()
    pair = ('I-utf', 'I-of') if language == 'icl' else ('P-utf16', 'P-header')
    for version, key in enumerate(pair, 1):
        check(cases[key], True, build, client, uri, version)

    if language == 'pdl':
        for ext, source in [('tcl', 'set n 3\n'), ('icl', cases['I-utf']['source'])]:
            uri = (folder / ('related.' + ext)).as_uri()
            client.notify('textDocument/didOpen', dict(textDocument=dict(
                uri=uri, version=1, languageId=ext, text=source)))
            diagnostics = client.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics'
                                      and m['params']['uri'] == uri, uri)['params']['diagnostics']
            if ext == 'icl':
                assert len(diagnostics) == 1 and 'Of' in diagnostics[0]['message'], diagnostics
            else:
                assert not diagnostics, diagnostics


def rule_tables(rows):
    docs = TESTS.parent / 'docs/tests/src'

    def read_table(name):
        entries = {}
        for line in (docs / name).read_text().splitlines():
            if not line.startswith(('| 6.', '| 7.', '| 8.')):
                continue
            clause, page, subject, status, detail, *examples = line[2:-2].split(' | ')
            key = clause.split()[0]
            assert key not in entries and detail.strip() not in ('', '—'), (name, key)
            entries[key] = (page, subject, status, examples)
        return entries

    matrix = read_table('ieee1687-rules.md')
    assert set(matrix) == {row['clause'] for row in rows}
    for row in rows:
        page, _, status, examples = matrix[row['clause']]
        if status in ('Local', 'Partial'):
            assert row['examples'].strip(), row['clause']
        assert (page, examples) == (row['page'], [row['examples'] or '—']), row['clause']

    remaining = read_table('ieee1687-remaining.md')
    expected = {key: row[:3] for key, row in matrix.items() if row[2] != 'Local'}
    assert remaining.keys() == expected.keys(), remaining.keys() ^ expected.keys()
    for key, entry in remaining.items():
        assert entry[:3] == expected[key], key


def evidence(cases):
    expected = {f'{lang}{i:02}' for lang, n in (('I', 150), ('P', 100)) for i in range(1, n+1)}
    # A vendor subset cannot make a strict success a compatibility error.
    for key, case in cases.items():
        assert not case['compat'] or case['strict'], key
    audit = {key for key, case in cases.items() if case['origin'] == 'audit'}
    assert audit == expected, sorted(audit ^ expected)
    with (FIXTURES / 'rules.csv').open(newline='') as stream:
        rows = list(csv.DictReader(stream))
    assert len(rows) == len({r['clause'] for r in rows}) == 509
    assert sum(r['audit'] == 'Gap' for r in rows) == 91
    rule_tables(rows)
    for row in rows:
        assert row['disposition'], row
        references = row['examples'].split()
        assert all(key in cases for key in references), row
        if row['audit'] == 'Gap':
            assert any(cases[key]['strict'] for key in references), row
            assert any(not cases[key]['strict'] for key in references), row
    for kind in ("ScanInPort ScanOutPort ShiftEnPort CaptureEnPort UpdateEnPort "
                 "DataInPort DataOutPort ToShiftEnPort ToCaptureEnPort ToUpdateEnPort "
                 "SelectPort ToSelectPort ResetPort ToResetPort TMSPort ToTMSPort "
                 "TCKPort ToTCKPort ClockPort ToClockPort TRSTPort ToTRSTPort "
                 "ToIRSelectPort AddressPort WriteEnPort ReadEnPort").split():
        assert kind in cases['I-allports']['source'].split(), kind
    for command in ("iPDLLevel iProcsForModule iProc iUseProcNameSpace iPrefix "
                    "iCall iReset iRead iWrite iScan iOverrideScanInterface iApply "
                    "iClock iClockOverride iRunLoop iMerge iTake "
                    "iRelease iNote iState iGetReadData iGetMiscompares iGetStatus iSetFail").split():
        assert any(not c['strict'] and command in re.findall(r'\w+', c['source'])
                   for c in cases.values() if c['language'] == 'pdl'), command


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--build', default='build', type=Path)
    parser.add_argument('--group')
    args = parser.parse_args()
    cases = json.loads((FIXTURES / 'validation.json').read_text())
    if not args.group:
        evidence(cases)
    failures = []
    count = 0
    with tempfile.TemporaryDirectory() as directory:
        folder = Path(directory)
        for language in ('icl', 'pdl'):
            subset = [(key, case) for key, case in cases.items() if case['language'] == language
                      and (not args.group or args.group == case['group'])]
            if not subset:
                continue
            if args.group in (None, 'profile'):
                profile(args.build, language, folder, cases)
            for strict in (False, True):
                client = Client(args.build / (language + '-lsp'), args=['--strict-ieee'] if strict else [])
                try:
                    client.request('initialize', {'rootUri': folder.as_uri()})
                    if strict and args.group in (None, 'profile'):
                        strict_buffers(client, language, folder, cases, args.build)
                    if language == 'pdl' and args.group is None:
                        for key in ['R01-tms-repeat', 'R06-adjacent'] + ([] if strict else ['J01-left']):
                            uri = (folder / (key + '.icl')).as_uri()
                            client.notify('textDocument/didOpen', dict(textDocument=dict(
                                uri=uri, version=1, languageId='icl', text=cases[key]['source'])))
                            result = client.wait(lambda m: m.get('method') == 'textDocument/publishDiagnostics'
                                                and m['params']['uri'] == uri, uri)
                            warning, = result['params']['diagnostics']
                            assert warning['severity'] == 2 and cases[key]['warning'] in warning['message'], warning
                    uri = (folder / ('live.' + language)).as_uri()
                    checks = subset
                    if strict and language == 'icl' and args.group in (None, 'profile'):
                        checks = subset + list(replacements(cases))
                    for version, (key, case) in enumerate(checks, 1):
                        count += 1
                        try:
                            check(case, strict, args.build, client, uri, version)
                        except AssertionError as exc:
                            failures.append(f'{key} strict={strict} {exc}')
                finally:
                    client.stop()
    print(f'{count} IEEE checks, {len(failures)} failures')
    for failure in failures:
        print(failure)
    return int(bool(failures) or not count)


if __name__ == '__main__':
    sys.exit(main())
