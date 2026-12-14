"""Exercise parameter sharing and resource diagnostics in strict ICL."""
import argparse
from pathlib import Path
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


def main(build):
    flags = ['--strict-ieee']
    cli = [build / 'icl-format', *flags]
    client = Client(build / 'icl-lsp', args=flags)
    uri = 'file:///nested-bindings.icl'
    warning = 'nested parameter checks incomplete'
    cases = [(hierarchy(20, distinct=True), warning),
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
                if not error:
                    pos = ds[0]['range']['start']
                    assert source.splitlines()[pos['line']][pos['character']:].startswith('Module'), ds
    finally:
        client.stop()
    print('Nested ICL parameters: shared, distinct and deep hierarchies passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--build', type=Path, default=Path('build'))
    main(parser.parse_args().build)
