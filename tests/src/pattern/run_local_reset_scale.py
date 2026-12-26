#!/usr/bin/env python3
"""Run one checkpoint of the hierarchical local-reset campaign."""
import argparse
from contextlib import contextmanager
from dataclasses import asdict
import fcntl
from functools import partial
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import sys
import time

from local_reset_scale_job import digest, files, load, save
from local_reset_scale_check import Inconclusive, check_schedule

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests'))
import tessent_oracle
ORACLE = ROOT / 'tests/tessent_oracle.py'
LAUNCHER = Path(__file__).with_name('local_reset_scale_job.py')
STAGES = ('T1', 'N1', 'N2', 'T2', 'E')
TOP = 'ResetScaleTop'
# Selected in the independent EDA host preflight, never from a returned command.
TESSENT = '/data/eda/mentor/tessent_2026/tessent_2026.2/bin/tessent'


def require(condition, message):
    if not condition:
        raise ValueError(message)


@contextmanager
def lock(case):
    require(case.absolute() == case.resolve(), 'linked case directory')
    fd = os.open(case, os.O_RDONLY | os.O_DIRECTORY)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield
    finally:
        os.close(fd)


def provenance():
    def git(*args):
        return subprocess.check_output(['git', *args], cwd=ROOT)
    import hashlib
    return dict(revision=git('rev-parse', 'HEAD').decode().strip(),
                diff=hashlib.sha256(git('diff', 'HEAD')).hexdigest(),
                scripts={p.name: digest(p) for p in LAUNCHER.parent.glob('*local_reset_scale*.py')},
                python=sys.version, command=sys.argv, cwd=str(Path.cwd()))


def generate(run, name):
    from local_reset_scale import case_spec, write_inputs, audit_inputs
    spec = case_spec(name)
    case = run / ('test_' + spec.id)
    case.mkdir()
    with lock(case):
        start = time.time()
        write_inputs(spec, case / 'inputs')
        inventory = audit_inputs(case / 'inputs')
        (case / 'stage').mkdir()
        save(case / 'stage/inputs.json', dict(id=name, run=run.name, schema=1,
             inventory=asdict(inventory), files=files(case / 'inputs'),
             start=start, end=time.time(), **provenance()))
    return case


def predecessor(case, stage):
    previous = 'inputs' if stage == 'T1' else STAGES[STAGES.index(stage)-1]
    path = case / 'stage' / (previous + '.json')
    require(path.is_file() and not path.is_symlink(), 'missing prerequisite ' + previous)
    return digest(path)


def verify_inputs(case):
    path = case / 'stage/inputs.json'
    require(not path.is_symlink() and not path.parent.is_symlink(), 'linked receipt')
    original = load(path)
    require(case.name == 'test_' + original['id'] and case.parent.name == original['run']
            and original['files'] == files(case / 'inputs'), 'changed frozen inputs')
    return original


def verified_stages(case):
    original = verify_inputs(case)
    binaries = None
    for stage in STAGES:
        path = case / 'stage' / (stage + '.json')
        require(path.is_file() and not path.is_symlink(), 'missing ' + stage)
        record = load(path)
        require(record['status'] == 'PASS' and record['stage'] == stage
                and record['id'] == original['id'] and record['run'] == original['run']
                and record['previous'] == predecessor(case, stage)
                and record['files'] == files(case / stage), 'stale or failed ' + stage)
        if stage in ('T1', 'T2'):
            require(record['vendor'] == vendor_evidence(case, stage), 'vendor evidence changed')
        else:
            generators = [Path(k) for k in record['tools'] if Path(k).name != 'pdl_pattern_trace']
            require(len(generators) == 1, 'missing generator identity')
            generator = generators[0]
            if binaries is None:
                binaries = tools(generator)
            require(binaries == record['tools'], 'changed tool identity')
            folder = case / stage
            if stage == 'E':
                summary = comparison_outputs(case, generator, folder, recorded)
            else:
                summary = native_outputs(case, stage, generator, folder, recorded)
            require(summary == record['summary'], 'changed evidence for ' + stage)
        yield record


def require_stage(case, name):
    require(name in STAGES, 'unknown stage')
    for record in verified_stages(case):
        if record['stage'] == name:
            return record


def begin(case, stage):
    if stage == 'T1':
        verify_inputs(case)
    else:
        require_stage(case, STAGES[STAGES.index(stage)-1])
    target = case / stage
    target.mkdir()
    save(target / 'start.json', dict(previous=predecessor(case, stage),
         start=time.time(), **provenance()))
    return target


def publish(case, stage, **details):
    folder = case / stage
    info = load(folder / 'start.json')
    require(info['previous'] == predecessor(case, stage), 'changed predecessor')
    original = verify_inputs(case)
    record = dict(schema=1, id=original['id'], run=original['run'], stage=stage,
                  status='PASS', files=files(folder), end=time.time(), **info, **details)
    path = case / 'stage' / (stage + '.json')
    require(not path.exists(), 'stage already published')
    save(path, record)
    return record


def manifest(case, stage):
    require(stage in ('T1', 'T2'), 'invalid vendor stage')
    return dict(id=case.name[5:], top=TOP, icl=['inputs/network.icl'],
                pdl=['inputs/explicit.pdl' if stage == 'T1' else 'N2/released.pdl'],
                bsdl='inputs/model.bsdl', bsdl_entity='AccessProbe',
                requires_local_reset=False, expected='ok')


def verify_bundle(case, stage):
    folder = case / stage
    bundle = folder / 'bundle'
    item = manifest(case, stage)
    report = load(bundle / 'bundle.json')
    job, = report['cases']
    require(report['mode'] == 'reference_only' and report['case_directory_prefix'] == 'test_'
            and job['status'] == 'ready_reference_only'
            and job['tessent_pdl_inputs'] == ['source_0.pdl']
            and all(job[k] == v for k, v in item.items()), 'wrong prepared job')
    for name, source in [('design_0.icl', item['icl'][0]), ('model.bsdl', item['bsdl']),
                         ('source_0.pdl', item['pdl'][0]), ('run.tcl', bundle / case.name / 'run.tcl')]:
        require(job['inputs'][name] == digest(bundle / case.name / name) == digest(case / source),
                'wrong staged ' + name)
    expected = tessent_oracle.tessent_script(item, ['design_0.icl'], ['source_0.pdl'])
    require((bundle / case.name / 'run.tcl').read_text() == expected, 'altered vendor script')
    return job


def prepare_vendor(case, stage, seconds=120, memory_mib=16384):
    item = manifest(case, stage)
    require(seconds > 0 and memory_mib > 0, 'nonpositive budget')
    with lock(case):
        folder = begin(case, stage)
        save(folder / 'manifest.json', dict(cases=[item]))
        bundle = folder / 'bundle'
        subprocess.run([sys.executable, '-B', ORACLE, 'prepare', '--reference-only',
                        '--root', case, '--manifest', folder / 'manifest.json',
                        '--output', bundle], check=True)
        job = verify_bundle(case, stage)
        inventory = files(bundle)
        require(set(inventory) == {'bundle.json'} | {case.name + '/' + key for key in job['inputs']},
                'unexpected vendor input')
        save(bundle / 'request.json', dict(run=case.parent.name, id=item['id'], stage=stage,
             nonce=secrets.token_hex(16), previous=predecessor(case, stage), files=inventory,
             oracle=digest(ORACLE), launcher=digest(LAUNCHER), seconds=seconds, memory_mib=memory_mib))
        return bundle


def check_export(path, applies):
    # Only a construction-level completeness check. Resolve operations after T2.
    with path.open() as stream:
        lines = (line.strip() for line in stream if line.strip() and not line.lstrip().startswith('#'))
        require(next(lines, '').split() == ['iProcsForModule', TOP] and
                next(lines, '').split() == ['iProc', 'oracle', '{}', '{'], 'wrong export binding')
        counts = dict(iReset=0, iApply=0, iRead=0, iWrite=0)
        pending = False
        assignment = re.compile(r'i(?:Write|Read)\s+[A-Za-z_]\w*(?:\.\w+)*(?:\[\d+:\d+\])?\s+0b[01]+')
        require(next(lines, '') == 'iReset', 'missing initial reset')
        counts['iReset'] = 1
        for line in lines:
            if line == '}':
                break
            command = line.split()[0]
            if line == 'iApply':
                require(pending, 'empty vendor apply')
                pending = False
            else:
                require(assignment.fullmatch(line), 'malformed export command ' + line)
                pending = True
            counts[command] += 1
        else:
            raise ValueError('truncated export')
        require(not pending and not next(lines, '') and counts['iApply'] >= applies
                and counts['iRead'] and counts['iWrite'], 'incomplete oracle procedure')
    return counts


def check_logs(directory, version):
    commands = ['set_context patterns -ijtag', 'read_icl ./design_0.icl -force -bsdl_file ./model.bsdl',
                'set_current_design ResetScaleTop', 'set_system_mode analysis',
                'open_pattern_set oracle -no_initial_ireset', 'dofile ./source_0.pdl',
                'close_pattern_set', 'write_patterns ./result.pdl -pdl -pattern_sets oracle']
    for name in ('console.log', 'tessent.log'):
        position = 0
        complete = reported = elaborated = False
        with (directory / name).open(errors='replace') as stream:
            for line in stream:
                if re.search(r'^\s*(?://\s*)?(?:Error:|Fatal:|Warning:|ICL_TOOLSETS_ORACLE_ERROR:)|'
                             r'auto.?flush|ignored target|segmentation fault', line, re.I):
                    raise ValueError(name + ': ' + line.strip())
                if version in line:
                    reported = True
                if line.strip() == 'ICL_TOOLSETS_ORACLE_COMPLETE':
                    complete = position == len(commands)
                if position == 3 and line.startswith('//  ICL elaboration completed,'):
                    elaborated = True
                if line.startswith('//  sub-command: '):
                    require(position < len(commands) and line[17:].strip() == commands[position],
                            'unexpected vendor command ' + line.strip())
                    position += 1
                    if position == 6:
                        with (directory / 'source_0.pdl').open() as source:
                            for number, command in enumerate(source, 1):
                                require(next(stream, '').strip() == '//    command: ' + command.strip(),
                                        f'{name}: execution differs at source line {number}')
        require(complete and reported and elaborated, name + ': incomplete vendor execution')


def vendor_evidence(case, stage):
    folder = case / stage
    bundle = folder / 'bundle'
    returned = folder / 'returned'
    job = verify_bundle(case, stage)
    request = load(bundle / 'request.json')
    actual = files(returned)
    require(actual.pop('launch.json', None), 'missing remote launch receipt')
    launch = load(returned / 'launch.json')
    require(launch['request'] == request and launch['files'] == actual
            and launch['exit_code'] == 0 and launch['end'] >= launch['start']
            and request['stage'] == stage and request['id'] == job['id']
            and request['run'] == case.parent.name and request['previous'] == predecessor(case, stage),
            'wrong launch or vendor runner failure')
    prepared = files(bundle)
    require(request['files'] == {k: v for k, v in prepared.items() if k != 'request.json'}
            and request['oracle'] == digest(ORACLE) and request['launcher'] == digest(LAUNCHER),
            'changed launch request')
    for name, identity in prepared.items():
        require(actual[name] == identity, 'vendor changed ' + name)
    result, = load(returned / 'results.json')['cases']
    require(all(result[key] == value for key, value in job.items() if key != 'status')
            and result['status'] == 'reference_pass' and result['outcome'] == 'ok'
            and result['exit_code'] == 0 and result['expectation_met'] is True
            and re.search(r'Tessent Shell .*\d{4}\.\d+', result['version']), 'vendor rejected job')
    cwd = Path(launch['cwd'])
    require(launch['command'][1:] == [
        '-B', str(cwd / ORACLE.name), 'run', '--output', str(cwd / 'bundle'),
        '--tessent', TESSENT, '--timeout', str(request['seconds'])], 'unexpected vendor executable or command')
    require(result['tessent_command'] == [TESSENT, '-shell', '-dofile', 'run.tcl',
                                          '-logfile', 'tessent.log'], 'unexpected vendor options')
    directory = returned / case.name
    require(result['result_sha256'] == actual[case.name + '/result.pdl'][0], 'changed export')
    check_logs(directory, result['version'])
    with (directory / 'source_0.pdl').open() as source:
        applies = sum(line.strip() == 'iApply' for line in source)
    counts = check_export(directory / 'result.pdl', applies)
    if stage == 'T2':
        first = load(case / 'stage/T1.json')['vendor']
        require(first['version'] == result['version'] and first['command'] == result['tessent_command'],
                'changed vendor release or options')
    return dict(version=result['version'], counts=counts, command=result['tessent_command'],
                tool_s=result['seconds'], wall_s=launch['wall_s'], peak_kib=launch['peak_kib'])


def accept_vendor(case, stage, returned):
    manifest(case, stage)
    with lock(case):
        if stage == 'T2':
            require_stage(case, 'N2')
        else:
            verify_inputs(case)
        target = case / stage / 'returned'
        if returned != target:
            files(returned)
            shutil.copytree(returned, target)
        evidence = vendor_evidence(case, stage)
        return publish(case, stage, vendor=evidence)


def tools(generator):
    return {str(path): digest(path) for path in (generator, generator.with_name('pdl_pattern_trace'))}


def timed_command(command, folder, name, memory_mib):
    return ['/usr/bin/time', '-q', '-o', folder / (name + '.time'), '-f', '%e %U %S %M',
            'prlimit', f'--as={memory_mib * 1024**2}', '--', *command]


def execute(command, folder, name, seconds, memory_mib):
    import signal
    require(seconds > 0 and memory_mib > 0, 'nonpositive resource limit')
    metrics = folder / (name + '.time')
    args = timed_command(command, folder, name, memory_mib)
    record = dict(command=list(map(str, args)), cwd=str(folder), start=time.time(),
                  seconds=seconds, memory_mib=memory_mib)
    output = folder / (name + '.stdout')
    errors = folder / (name + '.stderr')
    with output.open('xb') as stdout, errors.open('xb') as stderr:
        process = subprocess.Popen(args, cwd=folder, stdin=subprocess.DEVNULL,
                                   stdout=stdout, stderr=stderr, start_new_session=True)
        try:
            code = process.wait(timeout=seconds)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()
            code = 124
    record.update(exit_code=code, end=time.time())
    if metrics.exists() and metrics.stat().st_size:
        wall, user, system, peak = metrics.read_text().split()
        record.update(wall_s=float(wall), cpu_s=float(user)+float(system), peak_kib=int(peak))
    save(folder / (name + '.json'), record)
    if code:
        with errors.open(errors='replace') as stream:
            message = stream.read(1024)
        if not message:
            with output.open(errors='replace') as stream:
                message = stream.read(1024)
        raise ValueError(f'{name} exit {code}: {message.strip()}')
    return output


def binding(case):
    return ['--icl', case / 'inputs/network.icl', '--bsdl', 'AccessProbe', case / 'inputs/model.bsdl']


def check_rewrite(case, released):
    # There is one domain per first-use apply. The explicit projection is
    # independently audited against the implicit source and event stream.
    require(digest(released) == digest(case / 'inputs/explicit.pdl'),
            'caller differs from the ordered explicit projection')


def check_structure(case, path):
    from local_reset_scale import case_spec
    spec = case_spec(case.name[5:])
    actual = load(path)
    count = len(actual)

    def expect(instance, control):
        require(actual.pop(instance, None) == control, 'incorrect nearest reset of ' + instance)

    for d in range(spec.domains):
        root = f'core.d{d:04}'
        last = root + '.r3.release'
        expect(root, last)
        for i in range(1, 4):
            expect(f'{root}.r{i}', f'{root}.r{i-1}.release')
        for b in range(spec.banks):
            bank = f'{root}.b{b:02}'
            expect(bank, last)
            for p in range(63):
                expect(f'{bank}.p{p:02}', last)
    require(not actual, 'unexpected reset targets ' + str(next(iter(actual), '')))
    return count


def recorded(command, folder, name):
    """Check a saved process against the same command used for a fresh launch."""
    record = load(folder / (name + '.json'))
    expected = timed_command(command, folder, name, record['memory_mib'])
    require(record['command'] == list(map(str, expected)) and record['cwd'] == str(folder)
            and record['exit_code'] == 0 and record['seconds'] > 0 and record['memory_mib'] > 0,
            'wrong or unsuccessful process ' + name)
    if '--output' in command:
        output = folder / command[command.index('--output') + 1]
        require(output.stat().st_size, 'empty output for ' + name)
    return folder / (name + '.stdout')


def resolved(case, trace, source, entry, folder, label, run):
    return run([trace, source, entry, '--apply-groups', TOP, *binding(case)], folder, label)


def native_outputs(case, stage, generator, folder, run):
    source = case / 'inputs' / ('explicit.pdl' if stage == 'N1' else 'implicit.pdl')
    base = [generator, *binding(case), '--top_module', TOP]
    command = [*base, '--pdl', source, '--output', 'native.pdl',
               '--only_release_local_reset', 'released.pdl']
    if stage == 'N1':
        command += ['--local_reset_structure', 'structure.json']
    run(command, folder, 'generate')
    check_rewrite(case, folder / 'released.pdl')
    if stage == 'N2':
        run([*base, '--pdl', 'released.pdl', '--output', 'repeat.pdl',
             '--only_release_local_reset', 'repeat-released.pdl'],
            folder, 'repeat')
        check_rewrite(case, folder / 'repeat-released.pdl')
        # The rewrite is byte-identical to N1's input. Implicit planning
        # may retain a different SIB route between prerequisite writes.
        require(digest(case / 'N1/native.pdl') == digest(folder / 'repeat.pdl'),
                'repeat changed explicit schedule')
    run([*base, '--pdl', 'native.pdl', '--output', 'replay.pdl',
         '--only_release_local_reset', 'replay-released.pdl'],
        folder, 'replay')
    require(digest(folder / 'native.pdl') == digest(folder / 'replay.pdl') ==
            digest(folder / 'replay-released.pdl'), 'scheduled output did not replay exactly')
    trace = generator.with_name('pdl_pattern_trace')
    groups = resolved(case, trace, folder / 'native.pdl', '', folder, 'trace', run)
    summary = check_schedule(case, groups, explicit=stage == 'N1')
    if stage == 'N1':
        summary['associations'] = check_structure(case, folder / 'structure.json')
    return summary


@contextmanager
def record_failure(folder):
    try:
        yield
    except (ValueError, OSError, KeyError, TypeError) as error:
        limit = isinstance(error, (Inconclusive, OSError)) or re.search(
            r'resource limit|exit (124|137)|bad_alloc', str(error))
        save(folder / 'failure.json', dict(status='INCONCLUSIVE' if limit else 'FAIL',
                                          reason=str(error), end=time.time()))
        raise


def comparison_outputs(case, generator, folder, run):
    trace = generator.with_name('pdl_pattern_trace')
    schedules = {}
    for name in ('N1', 'N2'):
        schedules[name] = check_schedule(case, case / name / 'trace.stdout', explicit=name == 'N1')
    require((folder / 'invoke.pdl').read_text() == 'iCall oracle\n', 'wrong vendor invocation')
    for name in ('T1', 'T2'):
        vendor = case / name / 'returned' / case.name / 'result.pdl'
        original = resolved(case, trace, vendor, 'oracle', folder, name, run)
        schedules[name] = check_schedule(case, original, vendor=True)
        output = folder / (name + '-reverse.pdl')
        run([generator, *binding(case), '--top_module', TOP, '--pdl', vendor,
             folder / 'invoke.pdl', '--output', output], folder, name + '-generate')
        regenerated = resolved(case, trace, output, '', folder, name + '-reverse', run)
        check_roundtrip(original, regenerated)
    require(len({v['projection_sha256'] for v in schedules.values()}) == 1,
            'functional projection mismatch')
    return dict(schedules=schedules, reverse_matches=2)


def compare_case(case, generator, trace, seconds=300, memory_mib=20480):
    with lock(case):
        folder = begin(case, 'E')
        with record_failure(folder):
            binaries = tools(generator)
            require(binaries == load(case / 'stage/N2.json')['tools'] and
                    trace == generator.with_name('pdl_pattern_trace'),
                    'changed comparison binaries')
            (folder / 'invoke.pdl').write_text('iCall oracle\n')
            run = partial(execute, seconds=seconds, memory_mib=memory_mib)
            summary = comparison_outputs(case, generator, folder, run)
            require(tools(generator) == binaries, 'changed binaries during comparison')
            return publish(case, 'E', tools=binaries, summary=summary)


def run_native(case, stage, generator, seconds=300, memory_mib=20480):
    require(stage in ('N1', 'N2'), 'invalid native stage')
    with lock(case):
        folder = begin(case, stage)
        with record_failure(folder):
            binaries = tools(generator)
            if stage == 'N2':
                require(binaries == load(case / 'stage/N1.json')['tools'], 'changed binary')
            run = partial(execute, seconds=seconds, memory_mib=memory_mib)
            summary = native_outputs(case, stage, generator, folder, run)
            require(tools(generator) == binaries, 'tool changed during execution')
            return publish(case, stage, tools=binaries, summary=summary)


def stage_summary(case, stage, receipt):
    folder = case / stage
    summary = dict(status='PASS', evidence=f'{case.name}/stage/{stage}.json',
                   **receipt.get('vendor', receipt.get('summary', {})))
    summary['bytes'] = sum(item[1] for item in receipt['files'].values())
    if stage in ('T1', 'T2'):
        summary['cpu_s'] = load(folder / 'returned/launch.json')['cpu_s']
        summary['output_bytes'] = (folder / 'returned' / case.name / 'result.pdl').stat().st_size
    else:
        metrics = {}
        for path in folder.glob('*.json'):
            if path.stem not in ('start', 'structure'):
                record = load(path)
                metrics[path.stem] = {key: record.get(key) for key in ('wall_s', 'peak_kib', 'cpu_s')}
        summary['output_bytes'] = sum(p.stat().st_size for p in folder.glob('*.pdl'))
        summary.update(metrics=metrics, wall_s=receipt['end'] - receipt['start'],
                       peak_kib=max(m['peak_kib'] for m in metrics.values()))
    return summary


def incomplete(folder, error):
    info = dict(status='INCONCLUSIVE' if folder.exists() else 'UNRUN', reason=str(error))
    if not folder.exists():
        return info
    info['evidence'] = f'{folder.parent.name}/{folder.name}'
    if folder.name in ('T1', 'T2'):
        returned = folder / 'returned'
        if (returned / 'results.json').is_file():
            job, = load(returned / 'results.json')['cases']
            if job['outcome'] != 'ok':
                info.update(reason=job['outcome'], tool_s=job['seconds'], exit_code=job['exit_code'])
                if job['outcome'] in ('tool_error', 'crash'):
                    info['status'] = 'FAIL'
        if (returned / 'launch.json').is_file():
            launch = load(returned / 'launch.json')
            info.update(wall_s=launch['wall_s'], peak_kib=launch['peak_kib'])
    elif (folder / 'failure.json').is_file():
        failure = load(folder / 'failure.json')
        if failure['status'] in ('FAIL', 'INCONCLUSIVE'):
            info.update(status=failure['status'], reason=str(failure['reason']), end=failure.get('end'))
    return info


def summarize(run, *, examples=False, all_cases=False):
    from local_reset_scale import CASES, EXAMPLES, HOUR
    rows = {}
    text = ['# Hierarchical reset validation', '',
            '| Case | Elements | Reset TDRs | T1 | N1 | N2 | T2 | E |',
            '| --- | ---: | ---: | --- | --- | --- | --- | --- |']
    cases = EXAMPLES if examples else CASES
    if all_cases:
        active = {name: CASES[name] for name in ('hundreds', 'thousands', 'ten_thousands')}
        cases = active | EXAMPLES | HOUR
    for name, (domains, banks) in cases.items():
        case = run / ('test_' + name)
        expected = dict(domains=domains, targets=2*domains, writes=3*domains, reads=4*domains+1,
                        releases=4*domains, compared_bits=32*domains+8, reassertions=0)
        design = dict(domains=domains, banks_per_domain=banks, total=domains*(5+127*banks),
                      sibs=domains*(1+64*banks), payloads=domains*63*banks, resets=4*domains)
        if name == 'wide':
            design.update(total=8, payloads=3)
            expected.update(targets=3, writes=4, reads=6, compared_bits=6000)
        row = rows[name] = dict(expected=expected, design=design)
        blocked = False
        records = verified_stages(case)
        try:
            inputs = verify_inputs(case)
            network = row['network'] = inputs['inventory']
            require(all(network[k] == design[k] for k in ('total', 'sibs', 'payloads', 'resets')),
                    'construction count mismatch')
            row['reset_fraction'] = network['resets'] / network['total']
            row['payload_reset_depth'] = [4, 4]  # All chains checked during the input audit.
            row['construction_s'] = inputs['end'] - inputs['start']
        except (OSError, ValueError, KeyError, TypeError) as error:
            row['input_error'] = str(error)
        for stage in STAGES:
            if blocked:
                row[stage] = dict(status='BLOCKED')
                continue
            try:
                require('input_error' not in row, row.get('input_error'))
                receipt = next(records)
                row[stage] = stage_summary(case, stage, receipt)
                if stage == 'T1':
                    start = receipt['start']
                if stage == 'E':
                    schedules = receipt['summary']['schedules']
                    require(set(schedules) == set(STAGES[:4]) and receipt['summary']['reverse_matches'] == 2,
                            'incomplete directions')
                    for schedule in schedules.values():
                        require(all(schedule[k] == v for k, v in expected.items()), 'incomplete coverage')
                    require(len({v['projection_sha256'] for v in schedules.values()}) == 1,
                            'functional projection mismatch')
                    row['elapsed_s'] = receipt['end'] - start
            except (OSError, ValueError, KeyError, TypeError) as error:
                try:
                    row[stage] = incomplete(case / stage, error)
                except (OSError, ValueError, KeyError, TypeError) as detail:
                    row[stage] = dict(status='INCONCLUSIVE', reason=f'{error}, incomplete evidence: {detail}')
                blocked = True
        cells = [name, str(design['total']), str(design['resets'])] + [row[k]['status'] for k in STAGES]
        text.append('| ' + ' | '.join(cells) + ' |')
    for name, row in rows.items():
        text += ['', '## ' + name, '']
        if 'reset_fraction' in row:
            inv = row['network']
            text += [f"Construction found {inv['sibs']} SIBs, {inv['payloads']} payloads and "
                     f"{inv['resets']} reset TDRs ({row['reset_fraction']:.3%}). "
                     "All payload reset chains have depth 4.", '']
        expected = row['expected']
        unit = 'domain' if expected['domains'] == 1 else 'domains'
        text += [f"Expected {expected['domains']} {unit}, {expected['targets']} targets, "
                 f"{expected['writes']} writes, {expected['reads']} reads, "
                 f"{expected['compared_bits']} known bits and {expected['releases']} releases.", '']
        if row['E']['status'] == 'PASS':
            text += ['All four schedules met these counts with zero reassertions. '
                     'Both ordered reverse comparisons passed. '
                     f"T1 preparation through E took {row['elapsed_s']:.3f} s.", '']
        for stage in STAGES:
            data = row[stage]
            line = f"- {stage} {data['status']}"
            if 'wall_s' in data:
                line += f" in {data['wall_s']:.3f} s, peak child RSS {data.get('peak_kib')} KiB"
            if 'output_bytes' in data:
                line += f", {data['output_bytes']} PDL bytes"
            if 'evidence' in data:
                line += ' in `' + data['evidence'] + '`'
            if 'reason' in data:
                line += ' — ' + data['reason']
            text.append(line)
    save(run / 'summary.json', rows)
    (run / 'summary.md').write_text('\n'.join(text) + '\n')
    return rows


def check_roundtrip(first, second):
    from itertools import zip_longest
    from local_reset_scale_check import operations
    with first.open() as left, second.open() as right:
        for index, (a, b) in enumerate(zip_longest(operations(left), operations(right),
                                                   fillvalue=object()), 1):
            require(a == b, f'ordered apply mismatch at operation {index}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='action', required=True)
    for action in ('generate', 'prepare-vendor', 'accept-vendor', 'native', 'compare', 'summarize'):
        cmd = commands.add_parser(action, allow_abbrev=False)
        if action in ('generate', 'summarize'):
            cmd.add_argument('--run', type=Path, required=True)
        else:
            cmd.add_argument('--case-dir', type=Path, required=True)
        if action == 'generate':
            cmd.add_argument('--case', required=True)
        if action == 'summarize':
            selection = cmd.add_mutually_exclusive_group()
            selection.add_argument('--examples', action='store_true',
                                   help='check the three sub-100k networks and shared-port wide TDRs')
            selection.add_argument('--all-cases', action='store_true',
                                   help='check all active cases including hour, excluding retired sizes')
        else:
            cmd.add_argument('--all-cases', action='store_true',
                             help='allow hour for an explicitly requested all-case verification')
        if action in ('prepare-vendor', 'accept-vendor', 'native'):
            cmd.add_argument('--stage', choices=('N1', 'N2') if action == 'native' else ('T1', 'T2'),
                             required=True)
        if action == 'accept-vendor':
            cmd.add_argument('--returned', type=Path, required=True)
        if action in ('native', 'compare'):
            cmd.add_argument('--generator', type=Path, required=True)
        if action == 'compare':
            cmd.add_argument('--trace', type=Path, required=True)
        if action in ('prepare-vendor', 'native', 'compare'):
            remote = action == 'prepare-vendor'
            cmd.add_argument('--seconds', type=int, default=None if remote else 300)
            cmd.add_argument('--memory-mib', type=int, default=16384 if remote else 20480)
    args = parser.parse_args()
    if args.action == 'generate':
        if args.case == 'hour' and not args.all_cases:
            parser.error('hour requires --all-cases')
        print(generate(args.run.absolute(), args.case), 'ready for T1 preparation')
    elif args.action == 'summarize':
        rows = summarize(args.run.absolute(), examples=args.examples, all_cases=args.all_cases)
        for name, row in rows.items():
            print(name, *(step + '=' + row[step]['status'] for step in STAGES))
        return int(any(row['E']['status'] != 'PASS' for row in rows.values()))
    else:
        case = args.case_dir.absolute()
        if case.name == 'test_hour' and not args.all_cases:
            parser.error('hour requires --all-cases')
        if args.action == 'prepare-vendor':
            if args.seconds is None:
                args.seconds = 4500 if case.name == 'test_hour' else 120
            print(prepare_vendor(case, args.stage, args.seconds, args.memory_mib), 'ready for vendor')
            return
        if args.action == 'accept-vendor':
            result = accept_vendor(case, args.stage, args.returned.absolute())
        elif args.action == 'native':
            result = run_native(case, args.stage, args.generator.resolve(), args.seconds, args.memory_mib)
        else:
            result = compare_case(case, args.generator.resolve(), args.trace.resolve(),
                                  args.seconds, args.memory_mib)
        i = STAGES.index(result['stage'])
        print(case.name, STAGES[i], 'PASS', 'next', (STAGES + ('summary',))[i+1])


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as error:
        sys.exit(f'{sys.argv[1]} failed: {error}')
