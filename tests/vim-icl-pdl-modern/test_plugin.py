#!/usr/bin/env python3
"""Exercise the standalone runtime in real Vim/Neovim, optionally with vim-plug."""
import csv
import hashlib
from itertools import chain
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
PLUGIN = ROOT / 'vim-icl-pdl-modern'
SCRIPT = Path(__file__).with_name('syntax') / 'test_syntax.vim'


class Plugin(unittest.TestCase):
    def run_editor(self, editor, plug=None, install=False, fallback_first=False):
        executable = shutil.which(editor)
        if not executable:
            self.skipTest(f'{editor} not installed')
        with tempfile.TemporaryDirectory() as directory:
            temp = Path(directory)
            isolated = temp / 'vim-icl-pdl-modern'
            if PLUGIN.exists():
                shutil.copytree(PLUGIN, isolated)
            else:
                isolated.mkdir()
            if install:
                for command in [['init', '-b', 'main'], ['add', '.'],
                                ['-c', 'user.name=Plugin Test',
                                 '-c', 'user.email=plugin-test@example.invalid',
                                 '-c', 'commit.gpgsign=false',
                                 '-c', 'core.hooksPath=/dev/null',
                                 'commit', '-m', 'Standalone plugin fixture']]:
                    subprocess.run(['git', '-C', str(isolated), *command],
                                   check=True, capture_output=True, timeout=10)
            # No source tree, compiler, language server or other plugin is present.
            for filename in ['example.icl', 'example.pdl', 'plain.tcl', 'plain.cpp']:
                (temp / filename).write_text('')
            icl = re.findall(r'^([A-Za-z][A-Za-z0-9_]*) \{ return icl::IclParser::make_',
                             (ROOT / 'src/icl/icl_lexer.l').read_text(), re.MULTILINE)
            pdl = re.findall(r'\{"(i[A-Z][A-Za-z]+)", \{\d+,',
                             (ROOT / 'src/pdl/pdl_document.cc').read_text())
            self.assertGreater(len(icl), 70)
            self.assertEqual(len(pdl), 24)
            for language, words in [('icl', icl), ('pdl', pdl)]:
                (temp / ('keywords.' + language)).write_text(''.join(
                    word + ' sample;\n' for word in words))
            env = dict(os.environ, ICL_PDL_PLUGIN=isolated.as_uri() if install else str(isolated),
                       ICL_PDL_INSTALL='1' if install else '', ICL_PDL_TEMP=directory,
                       ICL_PDL_RESULT=str(temp / 'result'), ICL_PDL_PLUG=str(plug or ''),
                       ICL_PDL_FALLBACK_FIRST='1' if fallback_first else '',
                       NVIM_LOG_FILE=str(temp / 'nvim.log'))
            # A parent Vim must not select its runtime for Neovim.
            env.pop('VIM', None)
            env.pop('VIMRUNTIME', None)
            run = subprocess.run([executable, '-Nu', 'NONE', '-n', '-i', 'NONE',
                                  '-es', '-S', str(SCRIPT)],
                                 env=env, capture_output=True, text=True, timeout=30)
            result = temp / 'result'
            errors = result.read_text() if result.exists() else 'editor did not finish tests'
            self.assertEqual(run.returncode, 0, errors + run.stderr + run.stdout)
            self.assertEqual(errors, '')
            if install:
                checkout = temp / 'plugged/vim-icl-pdl-modern'
                tracked = subprocess.check_output(['git', '-C', str(checkout), 'ls-files'])
                expected = subprocess.check_output(['git', '-C', str(isolated), 'ls-files'])
                self.assertEqual(tracked, expected)
                for unrelated in ('src', 'tests', 'build', 'Makefile'):
                    self.assertFalse((checkout / unrelated).exists(), unrelated)
            print(editor, 'vim-plug' if plug else 'standalone',
                  (temp / 'timings').read_text().strip(), flush=True)

    def test_vim_standalone(self):
        self.run_editor('vim')

    def test_neovim_standalone(self):
        self.run_editor('nvim')

    def test_vim_plug_lazy_loading(self):
        plug = Path(os.environ.get('VIM_PLUG', Path.home() / '.vim/autoload/plug.vim'))
        if not plug.is_file():
            self.skipTest('vim-plug absent; set VIM_PLUG to its plug.vim')
        for editor in ('vim', 'nvim'):
            for fallback_first in (False, True):
                with self.subTest(editor=editor, fallback_first=fallback_first):
                    self.run_editor(editor, plug, fallback_first=fallback_first)

    def test_vim_plug_install_only_runtime(self):
        plug = Path(os.environ.get('VIM_PLUG', Path.home() / '.vim/autoload/plug.vim'))
        if not plug.is_file():
            self.skipTest('vim-plug absent; set VIM_PLUG to its plug.vim')
        self.run_editor('vim', plug, install=True)


def rule_examples(language):
    """Check statement, property and command positions independently of the plugin."""
    root = ROOT / 'tests/cases/ieee1687'
    inputs = json.loads((root / 'validation.json').read_text())
    groups = {'LocalParameter': 'iclDeclaration', 'RefEnum': 'iclTypeReference'}
    # The clause subjects name statements, but omit properties in their bodies.
    for name in ('AccessTogether ActivePolarity AddressValue FreqDivider FreqMultiplier '
                 'Period iApplyEndState LaunchEdge AllowBroadcastOnScanInterface Chain '
                 'DefaultLoadValue DifferentialInvOf Enable InputPort Port ResetValue '
                 'Source CaptureSource ScanInSource ReadDataSource WriteDataSource '
                 'WriteEnSource ReadCallBack WriteCallBack BSDLEntity ActiveSignals').split():
        groups[name] = 'iclProperty'
    with (root / 'rules.csv').open(newline='') as stream:
        for rule in csv.DictReader(stream):
            subject = rule['subject']
            word = subject.split()[0]
            if subject.endswith(' command'):
                groups[word] = 'pdlCommand'
            elif subject.endswith(' statement') or word == 'Parameter':
                if word.endswith('Port'):
                    groups[word] = 'iclPort'
                elif word in ('Module', 'Enum'):
                    groups[word] = 'iclTypeKeyword'
                else:
                    groups[word] = 'iclDeclaration'

    # Use byte columns because R05-keyword uses ActiveSignals both as a
    # property (column 21) and as a name (column 49) on the same line.
    exceptions = {
        ('R05-keyword', 6, 5): 'iclName',
        ('R05-keyword', 6, 37): 'iclName',
        ('R05-keyword', 6, 49): 'iclName',
        ('R05-keyword', 6, 64): 'iclName',
        ('R05-generic', 5, 5): '',
        ('R05-generic', 6, 10): '',
        ('R05-generic-opaque', 1, 41): '',
        ('R04-generic', 5, 5): '',
        ('R04-generic', 6, 10): '',
        ('T11-quoted-head', 3, 9): 'tclString',
    }
    boundary = r'(?:^|[{};])' if language == 'icl' else r'(?:^|[;{\[])'
    start = re.compile(boundary + r'\s*([a-zA-Z]\w*)(?=$|[\s;}\]])')
    examples = {}
    for key, item in inputs.items():
        if item['language'] != language:
            continue
        lines = item['source'].split('\n')
        probes = []
        for number, line in enumerate(lines, 1):
            for match in start.finditer(line):
                word = match[1]
                group = groups.get(word, '')
                if group.startswith(language):
                    column = len(line[:match.start(1)].encode()) + 1
                    expected = exceptions.get((key, number, column), group)
                    probes.append([number, column, expected])
                    probes.append([number, column + len(word) - 1, expected])
        examples[key] = [lines, probes]
    return examples


def rule_contexts(language):
    """Locate each fixture token in source order using Vim's byte columns."""
    contexts = json.loads(SCRIPT.with_name('rule_contexts.json').read_text())
    examples = {}
    for clause, (source, *tokens) in contexts[language].items():
        lines = source.split('\n')
        row = 1
        line = lines[0].encode()
        offset = 0
        probes = []
        for word, group in tokens:
            token = word.encode()
            start = line.find(token, offset)
            while start < 0:
                if row == len(lines):
                    raise ValueError(f'{clause}: missing token {word!r}')
                line = lines[row].encode()
                row += 1
                start = line.find(token)
            offset = start + len(token)
            probes.extend([[row, start + 1, group], [row, offset, group]])
        examples[clause] = [lines, probes]
    return examples


class Corpus(unittest.TestCase):
    def test_rule_links(self):
        """Require lexical evidence for every provision, independent of parser coverage."""
        root = ROOT / 'tests/cases/ieee1687'
        with (root / 'rules.csv').open(newline='') as stream:
            rules = list(csv.DictReader(stream))
        # Keep the 2014 inventory intact as new examples are linked.
        self.assertEqual(len({rule['clause'] for rule in rules}), 509)
        self.assertGreaterEqual(sum(bool(rule['examples']) for rule in rules), 354)
        for language in ('icl', 'pdl'):
            heads = {}
            contexts = rule_contexts(language)
            for key, (lines, probes) in chain(rule_examples(language).items(), contexts.items()):
                # Each word has two probes, at its first and last bytes.
                heads[key] = set()
                for (row, start, group), (_, end, _) in zip(probes[::2], probes[1::2]):
                    if group in ('iclPort', 'iclDeclaration', 'iclTypeKeyword', 'pdlCommand'):
                        heads[key].add(lines[row - 1].encode()[start - 1:end].decode())
            linked = heads.keys() - contexts.keys()
            for rule in rules:
                clause = rule['clause']
                expected_language = 'icl' if clause.startswith('6.') else 'pdl'
                if not rule['examples'] and clause == '7.6(e)':
                    # The initial state example shows ICL load and reset values.
                    expected_language = 'icl'
                if language != expected_language:
                    continue
                with self.subTest(clause=clause):
                    subject = rule['subject']
                    word = subject.split()[0]
                    named = subject.endswith((' command', ' statement')) or word == 'Parameter'
                    cases = rule['examples'].split()
                    # A statement head alone says nothing about, for example,
                    # a numeric literal or a comment in the linked example.
                    if not cases or not named:
                        self.assertIn(clause, contexts)
                        self.assertGreater(len(contexts[clause][1]), 2)
                        if named:
                            self.assertIn(word, heads[clause])
                    if not cases:
                        continue
                    self.assertFalse(set(cases) - linked)
                    words = set().union(*(heads[key] for key in cases))
                    self.assertTrue(words)
                    if clause in ('6.4.6.3(c)', '6.4.6.4(c)', '6.4.6.5(c)'):
                        # Internal modules with a register may omit these ports.
                        self.assertTrue(any('ScanRegister' in heads[key] and word not in heads[key]
                                            for key in cases))
                    elif clause == '6.4.6.11(d)':
                        # Page 94 refers to the output despite the SelectPort heading.
                        self.assertIn('ToSelectPort', words)
                    elif named:
                        self.assertIn(word, words)

    def run_corpus(self, editor):
        executable = shutil.which(editor)
        if not executable:
            self.skipTest(f'{editor} not installed')
        probes = json.loads(SCRIPT.with_name('corpus_probes.json').read_text())
        for language in ('icl', 'pdl'):
            with self.subTest(language=language), tempfile.TemporaryDirectory() as directory:
                temp = Path(directory)
                files = sorted((ROOT / 'tests').rglob('*.' + language))
                self.assertTrue(files, f'no {language} corpus files')
                before = {str(path): hashlib.sha256(path.read_bytes()).hexdigest()
                          for path in files}
                selected = {str(ROOT / path): checks for path, checks in probes.items()
                            if path.endswith('.' + language)}
                self.assertTrue(selected)
                self.assertTrue(selected.keys() <= before.keys())
                examples = rule_examples(language)
                self.assertTrue(examples)
                contexts = rule_contexts(language)
                self.assertFalse(examples.keys() & contexts.keys())
                examples.update(contexts)
                manifest = {'files': list(before), 'probes': selected, 'examples': examples}
                (temp / 'manifest.json').write_text(json.dumps(manifest))
                shutil.copytree(PLUGIN, temp / 'plugin')
                env = dict(os.environ, ICL_PDL_PLUGIN=str(temp / 'plugin'),
                           ICL_PDL_TEMP=directory, ICL_PDL_LANGUAGE=language,
                           NVIM_LOG_FILE=str(temp / 'nvim.log'))
                env.pop('VIM', None)
                env.pop('VIMRUNTIME', None)
                run = subprocess.run(
                    [executable, '-Nu', 'NONE', '-n', '-i', 'NONE', '-R', '-es',
                     '-S', str(SCRIPT.with_name('test_corpus.vim'))],
                    env=env, capture_output=True, text=True, timeout=600)
                result = temp / 'result.json'
                self.assertTrue(result.exists(), run.stderr + run.stdout)
                report = json.loads(result.read_text())
                self.assertEqual(run.returncode, 0, report)
                self.assertEqual(report['errors'], [])
                self.assertEqual(report['files'], len(files))
                self.assertEqual(report['probes'], sum(map(len, selected.values())))
                self.assertEqual(report['examples'], len(examples))
                expected = sum(len(checks) for _, checks in examples.values())
                self.assertGreater(expected, 0)
                self.assertEqual(report['rule_probes'], expected)
                self.assertGreater(report['lines'], 0)
                for path, digest in before.items():
                    self.assertEqual(hashlib.sha256(Path(path).read_bytes()).hexdigest(),
                                     digest, f'corpus file modified: {path}')
                print(editor, language, json.dumps(report), flush=True)

    def test_vim_collected_files(self):
        self.run_corpus('vim')

    def test_neovim_collected_files(self):
        self.run_corpus('nvim')


if __name__ == '__main__':
    unittest.main()
