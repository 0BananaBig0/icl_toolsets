"""Exercise each IEEE fixture through both CLI and live buffer paths."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

TESTS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TESTS))
from lsp_test import Client

FIXTURES = TESTS / 'cases/ieee1687'


def run(command, source):
    return subprocess.run(command, input=source, text=True, capture_output=True, timeout=10)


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
    path = folder / ('invalid.' + language)
    path.write_text(bad)
    assert run(command + ['-w', path], '').returncode == 2 and path.read_text() == bad


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--build', default='build', type=Path)
    parser.add_argument('--group')
    args = parser.parse_args()
    cases = json.loads((FIXTURES / 'validation.json').read_text())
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
                    uri = (folder / ('live.' + language)).as_uri()
                    for version, (key, case) in enumerate(subset, 1):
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
