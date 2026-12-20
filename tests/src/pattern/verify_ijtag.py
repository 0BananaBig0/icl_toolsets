#!/usr/bin/env python3
"""Compare a scheduled ICL access network with independent design evidence."""

import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import resource
import subprocess
import sys
import tempfile

MODEL = Path(__file__).resolve().parents[3] / 'build/ijtag_model'
HANDOFF, TMS, FORWARD, CLOCK, STARTUP, RESET, OPAQUE, TAP, ALL = RULES = (
    '6.4.5(k)',
    '6.4.6.15(b)',
    '6.4.6.16(f)',
    '6.4.6.19(a)',
    '6.4.6.22(a)',
    '6.4.8(h)',
    '6.4.16(c)',
    '6.4.17(c)',
    '6.7(c)',
)
PASS, FAIL, GAP, NA = 'pass', 'fail', 'unresolved', 'not applicable'
LIMIT = 64 * 1024 * 1024


def require(condition, message):
    if not condition:
        raise ValueError(message)


def names(values):
    return (
        isinstance(values, list)
        and all(isinstance(v, str) and v for v in values)
        and len(values) == len(set(values))
    )


def parse(text):
    def unique(items):
        result = {}
        for key, value in items:
            require(key not in result, 'duplicate field ' + key)
            result[key] = value
        return result

    def invalid(value):
        raise ValueError('invalid JSON number ' + value)

    return json.loads(text, object_pairs_hook=unique, parse_constant=invalid)


def read(path):
    with path.open('rb') as f:
        data = f.read(LIMIT + 1)
    require(len(data) <= LIMIT, f'input too large: {path}')
    return data


def digest(data):
    return hashlib.sha256(data).hexdigest()


def verdict(values):
    return max(values, default=NA, key=(NA, PASS, GAP, FAIL).index)


class Results:
    def __init__(self):
        self.entries = defaultdict(list)

    def record(self, group, name, status, **details):
        self.entries[group].append(dict(object=name, status=status, **details))

    def status(self, group):
        return verdict(row['status'] for row in self.entries[group])

    def compare(self, group, name, expected, observed, **details):
        status = GAP if observed is None else PASS if observed == expected else FAIL
        self.record(group, name, status, expected=expected, observed=observed, **details)

    def bits(self, group, name, expected, observed, event):
        if observed is None:
            self.compare(group, name, expected, None, event=event)
            return False
        require(
            isinstance(observed, str)
            and len(observed) == len(expected)
            and not set(observed) - set('01xz'),
            f'invalid sample {event} {name}',
        )
        gap = None
        for i, (want, got) in enumerate(zip(expected, observed)):
            if want == 'x' or got == want:
                continue
            if got in 'xz':
                if gap is None:
                    gap = i
                continue
            self.record(group, name, FAIL, expected=expected, observed=observed, event=event, bit=i)
            return False
        self.record(
            group,
            name,
            GAP if gap is not None else PASS,
            expected=expected,
            observed=observed,
            event=event,
            bit=gap,
        )
        return gap is None


def module_at(modules, top, path):
    module = modules[top]
    for part in path.split('.') if path else ():
        module = modules[module['cells'][part]['type']]
    return module


def indices(port):
    start = port.get('offset', 0)
    order = list(range(start, start + len(port['bits'])))
    return order if port.get('upto', 0) else order[::-1]


def tap_check(out, links, taps, ports):
    if taps is None or ports is None:
        out.record(TAP, 'device', GAP, reason='missing device pin inventory')
        return

    def identity(pins):
        required = {'tap_scan_mode', 'tap_scan_clock', 'tap_scan_in', 'tap_scan_out'}
        if not required <= pins.keys() <= required | {'tap_scan_reset'}:
            return None
        result = []
        for role, pin in sorted(pins.items()):
            port = ports.get(pin)
            if not port or len(port['bits']) != 1 or type(port['bits'][0]) != int:
                return None
            result.append((role, port['bits'][0]))
        return tuple(result)

    expected = Counter(identity(p) for p in taps)
    actual = Counter(identity(p) for p in links.values())
    unknown_expected, unknown_actual = expected.pop(None, 0), actual.pop(None, 0)
    if unknown_expected or unknown_actual:
        out.record(TAP, 'device', GAP, reason='unresolved TAP pin')
    if len(taps) != len(links):
        out.compare(TAP, 'link count', len(taps), len(links))
    for key in sorted(expected.keys() | actual.keys()):
        count, found = expected[key], actual[key]
        if max(count, found) > 1:
            out.record(
                TAP, str(key), FAIL, reason='duplicate physical TAP', expected=count, observed=found
            )
        elif not ((not count and unknown_expected) or (not found and unknown_actual)):
            out.compare(TAP, str(key), count, found)


def structure(out, config, model, rtl):
    """Port roles and usage are reviewed independently of ICL."""
    startup = {}
    scopes = config.get('scopes', {})
    modules, top = rtl['modules'], config['rtl_top']
    root = modules.get(top, {}).get('ports')
    tap_check(out, model['links'], config.get('taps'), root)
    mapped = set()
    by_scope = {}
    for scope in sorted(scopes.keys() | model['scopes'].keys()):
        info = scopes.get(scope, {})
        prefix = scope + '.' if scope else ''
        declarations = model['scopes'].get(scope, [])
        roles = info.get('roles', {})
        require(
            info.keys() <= {'path', 'roles', 'low', 'iclock', 'retarget', 'complete'}
            and all(isinstance(role, str) and role for role in roles.values()),
            'invalid scope ' + scope,
        )
        for key in ('iclock', 'low', 'retarget'):
            require(names(info.get(key, [])), f'invalid {scope} {key} inventory')
        retarget = set(info.get('retarget', []))
        require(
            all(roles[k] in ('TMSPort', 'ToTMSPort') for k in retarget & roles.keys()),
            f'conflicting retarget role in {scope}',
        )
        ports = {}
        complete = info.get('complete') is True
        try:
            path = info['path']
            require(
                isinstance(path, str) and path not in mapped and (scope != '' or path == ''),
                'ambiguous scope map',
            )
            mapped.add(path)
            ports = module_at(modules, top, path)['ports']
        except KeyError:
            complete = False
        if (
            not complete
            or not {'low', 'iclock', 'retarget'} <= info.keys()
            or ports.keys() - roles.keys()
            or (retarget | set(info.get('low', [])) | set(info.get('iclock', []))) - roles.keys()
        ):
            for rule in (HANDOFF, TMS, FORWARD, CLOCK, STARTUP, ALL):
                out.record(rule, scope, GAP, reason='incomplete port inventory')
        declared = defaultdict(list)
        for port in declarations:
            declared[port['name'].removeprefix(prefix)].append(port)
        pin_bits = by_scope[scope] = {}
        for name, pin in ports.items():
            require(
                pin['direction'] in ('input', 'output', 'inout')
                and isinstance(pin['bits'], list)
                and pin['bits']
                and type(pin.get('offset', 0)) is int
                and pin.get('upto', 0) in (0, 1),
                f'invalid port {prefix}{name}',
            )
            order = indices(pin)
            pin_bits.update({(prefix + name, i): b for i, b in zip(order, reversed(pin['bits']))})
        for name in sorted(
            roles.keys()
            | declared.keys()
            | set(info.get('iclock', []))
            | set(info.get('retarget', []))
        ):
            full = prefix + name
            role, parts, pin = roles.get(name), declared[name], ports.get(name)
            groups = [HANDOFF]
            if role == 'TMSPort':
                groups.append(ALL)
                if name in info.get('retarget', []):
                    groups.append(TMS)
            if role == 'ToTMSPort' and name in info.get('retarget', []):
                groups.append(FORWARD)
            if name in info.get('iclock', []):
                groups.append(CLOCK)
            if not parts and role == 'functional' and groups == [HANDOFF]:
                continue
            for rule in groups:
                if complete and parts and not pin:
                    out.record(rule, full, FAIL, reason='missing RTL pin')
                    continue
                if role is None or (not pin and not complete):
                    out.record(rule, full, GAP, reason='missing mapping')
                    continue
                if not parts:
                    out.record(rule, full, FAIL, reason='missing ICL declaration')
                    continue
                if len(parts) != 1:
                    out.record(rule, full, GAP, reason='segmented port')
                    continue
                if any(type(b) != int for b in pin['bits']) or len(set(pin['bits'])) != len(
                    pin['bits']
                ):
                    out.record(rule, full, GAP, reason='ambiguous or constant bit mapping')
                part = parts[0]
                want = [
                    'ClockPort' if rule == CLOCK else role,
                    pin['direction'],
                    indices(pin),
                    name in info.get('low', []),
                    True,
                ]
                step = 1 if part['right'] >= part['left'] else -1
                got = [
                    part['kind'],
                    'input' if part['input'] else 'output',
                    list(range(part['left'], part['right'] + step, step)),
                    part['low'],
                    part['authored'],
                ]
                out.compare(rule, full, want, got, origin=part['origin'])
                if scope and rule in (CLOCK, TMS, ALL) and part['kind'] == role:
                    parent = scope.rpartition('.')[0]
                    rtl_parent, _, cell = path.rpartition('.')
                    source = by_scope.get(parent, {})
                    expected = [source.get(tuple(s)) if s else None for s in part['source']]
                    actual = None
                    if scopes.get(parent, {}).get('path') == rtl_parent:
                        instance = module_at(modules, top, rtl_parent)['cells'][cell]
                        actual = instance.get('connections', {}).get(name)
                    if not expected or not actual or any(type(b) != int for b in expected + actual):
                        out.record(rule, full, GAP, reason='unresolved parent binding')
                    else:
                        out.compare(rule, full, expected, actual[::-1])
                if role == 'ToTMSPort' and part['kind'] == role:
                    sources = [pin_bits.get(tuple(s)) if s else None for s in part['source']]
                    if not sources or any(type(b) != int for b in sources):
                        out.record(rule, full, GAP, reason='unresolved TMS driver')
                    else:
                        out.compare(rule, full, sources, pin['bits'][::-1])
            for part in parts:
                if part['kind'] == 'ToTRSTPort' and not any(
                    p['kind'] == 'TRSTPort' and p['authored'] for p in declarations
                ):
                    startup[full] = ('01' if part['low'] else '10') * (
                        abs(part['left'] - part['right']) + 1
                    )
    return startup


def events_for(out, model, config, startup):
    events = []
    work = 0
    selected = set()

    def event(kind, target, edges, **details):
        nonlocal work
        work += len(edges)
        require(work <= 1000000, 'event work limit')
        events.append(dict(id=len(events), kind=kind, target=target, edges=edges, **details))

    if startup:
        event('power', '-', 'PF', levels=startup)
    for i, probe in enumerate(model['probes']):
        name, bits = probe['target'], probe['bits']
        if 'reason' in probe:
            out.record('coverage', name, GAP, probe=i, reason=probe['reason'])
            continue
        event('reset', name, 'AR', probe=i)
        for step in probe['steps']:
            prefix = {'ir': 'I', 'dr': 'D', 'scan': ''}[step['phase']]
            event('scan', name, prefix + 'C' + 'S' * len(step['si']) + 'U', probe=i, **step)
            selected.update(step['loads'])
            selected.update(f'{k}:{v}' for k, v in step['route'].items())
        event('reset', name, 'AR', probe=i, prior=bits)
    for name in model['registers']:
        out.record(
            'coverage',
            name,
            PASS if name in selected else GAP,
            reason='selected' if name in selected else 'not authorized or unreachable',
        )
    for name, count in model['muxes'].items():
        for row in range(count):
            key = f'{name}:{row}'
            out.record(
                'coverage',
                key,
                PASS if key in selected else GAP,
                reason='selected' if key in selected else 'no authorized route',
            )
    remaining = config.get('budget', 128) - len(model['probes'])
    for name, width in model['opaque'].items():
        latency = config.get('opaque', {}).get(name)
        if latency is None or not width:
            out.record(OPAQUE, name, GAP, reason='unknown or unauthorized latency')
        elif latency != width:
            out.compare(OPAQUE, name, width, latency)
        else:
            require(width <= 65536, 'opaque length limit')
            # A unique leading marker prevents periodic slips from matching.
            pattern = '00001' + '101' * (width // 3 + 5)
            for bits in (pattern, pattern.translate(str.maketrans('01', '10'))):
                if remaining <= 0:
                    out.record(OPAQUE, name, GAP, reason='budget exhausted')
                    out.record('coverage', name, GAP, reason='budget exhausted')
                    break
                remaining -= 1
                out.record('coverage', name, PASS, reason='shift scheduled')
                event('shift', name, 'S' * len(bits), si=bits, so='x' * width + bits[:-width])
    return events


def validate_sample(event, row, widths, muxes):
    fields = {
        'power': {'state'},
        'scan': {'state', 'so', 'route'},
        'reset': {'state', 'asserted'},
        'shift': {'so'},
    }
    kind = event['kind']
    require(row.keys() <= fields[kind] | {'id', 'edges'}, 'unexpected observation')
    if 'edges' in row:
        require(isinstance(row['edges'], str), 'invalid edges')
    if kind == 'power':
        widths = {k: len(v) for k, v in event['levels'].items()}
    for field in ('state', 'asserted'):
        for key, bits in row.get(field, {}).items():
            require(
                key in widths
                and isinstance(bits, str)
                and len(bits) == widths[key]
                and not set(bits) - set('01xz'),
                f'invalid {field} sample {key}',
            )
    if 'so' in row:
        bits = row['so']
        require(
            isinstance(bits, str) and len(bits) == len(event['so']) and not set(bits) - set('01xz'),
            'invalid SO sample',
        )
    for key, branch in row.get('route', {}).items():
        require(
            key in muxes and (branch is None or type(branch) is int and 0 <= branch < muxes[key]),
            f'invalid branch sample {key}',
        )


def compare(out, model, events, rows, points):
    widths = model.get('widths') or {k: len(v) for k, v in model['registers'].items()}
    priors = defaultdict(set)
    last = {}
    observed = set()
    for e in events:
        i, kind, name = e['id'], e['kind'], e['target']
        row = rows[i] if rows else {}
        validate_sample(e, row, widths, model.get('muxes', {}))
        edge = row.get('edges')
        out.compare('replay', 'edges', e['edges'], edge, event=i)
        state = row.get('state', {})

        def sample(group, point, want, values, label):
            got = values.get(point) if point in points else None
            return out.bits(group, point + ' ' + label, want, got, i)

        if kind == 'power':
            for point, levels in e['levels'].items():
                sample(STARTUP, point, levels, state, 'power/first use')
        elif kind == 'scan':
            serial_ok = out.bits('replay', e['output'], e['so'], row.get('so'), i)
            valid = serial_ok and edge == e['edges']
            witnessed = set()
            for mux, branch in e['route'].items():
                seen = row.get('route', {}).get(mux) if mux in points else None
                out.compare('replay', mux, branch, seen, event=i)
                if seen == branch:
                    witnessed.add(f'{mux}:{branch}')
                else:
                    valid = False
            for reg in sorted(last.keys() - e['loads'].keys()):
                sample('replay', reg, last[reg], state, 'hold')
            for reg, bits in e['loads'].items():
                if sample('replay', reg, bits, state, 'update'):
                    last[reg] = bits
                    witnessed.add(reg)
                else:
                    last.pop(reg, None)
                    valid = False
            if valid:
                observed.update(witnessed)
        elif kind == 'reset':
            if 'prior' in e and last.get(name) != e['prior']:
                out.record(RESET, name, GAP, reason='unproven prior', event=i)
            after = {}
            for reg, reset in model['registers'].items():
                prior = last.get(reg)
                if prior and 'prior' in e and 'x' not in prior and edge == e['edges']:
                    priors[reg].add(prior)
                value = reset or prior
                if value:
                    sample(RESET, reg, value, row.get('asserted', {}), 'assert')
                    sample(RESET, reg, value, state, 'release')
                # An uninitialized bit may first become observable at assertion.
                # Even that bit must not change on release with TCK stopped.
                released = state.get(reg) if reg in points else None
                if released:
                    asserted = row.get('asserted', {}).get(reg)
                    if not reset and asserted and (not prior or 'x' in prior):
                        out.bits(RESET, reg + ' retention', asserted.replace('z', 'x'), released, i)
                    if set(released) & set('01'):
                        after[reg] = released.replace('z', 'x')
                if 'x' in reset:
                    out.record(RESET, reg, GAP, reason='unknown reset value')
            last = after
        else:
            out.bits(OPAQUE, name, e['so'], row.get('so') if name in points else None, i)
        if kind != 'scan':
            rule = {'power': STARTUP, 'reset': RESET, 'shift': OPAQUE}[kind]
            out.compare(rule, name, e['edges'], edge, event=i)
    for name in model['registers']:
        if not priors[name] or any(len(set(bits)) < 2 for bits in zip(*priors[name])):
            out.record(RESET, name, GAP, reason='need both prior values at each bit')
    for rule in (STARTUP, RESET, OPAQUE):
        if out.status(rule) != NA:
            out.record('replay', rule, out.status(rule))
    return sorted(observed)


def run(command, cwd, **kwargs):
    # Bound tool output before loading it into the verifier.
    def limit_files():
        resource.setrlimit(resource.RLIMIT_FSIZE, (LIMIT, LIMIT))

    with tempfile.TemporaryFile() as stdout, tempfile.TemporaryFile() as stderr:
        result = subprocess.run(
            command,
            cwd=cwd,
            stdout=stdout,
            stderr=stderr,
            text=True,
            timeout=60,
            preexec_fn=limit_files,
            **kwargs,
        )
        stderr.seek(0)
        require(
            result.returncode == 0,
            f'{command[0]} failed: {stderr.read(2048).decode(errors="replace")}',
        )
        stdout.seek(0)
        return stdout.read().decode()


def verify(args, tmp):
    data = read(args.manifest)
    config = parse(data)
    require(
        config.keys()
        <= {
            'top',
            'revision',
            'rtl_top',
            'icl',
            'bsdl',
            'strict',
            'scopes',
            'taps',
            'budget',
            'loads',
            'opaque',
            'observe',
            'timing',
        },
        'unknown manifest key',
    )
    directory = args.manifest.resolve().parent
    inventory = read(args.yosys)
    rtl = parse(inventory)
    require(
        all(isinstance(config[key], str) and config[key] for key in ('revision', 'top', 'rtl_top'))
        and names(config['icl'])
        and config['icl']
        and names(config.get('observe', []))
        and all(names(v) and v for v in config['loads'].values())
        and isinstance(config.get('taps', []), list)
        and all(type(n) is int and n > 0 for n in config.get('opaque', {}).values())
        and type(config['strict']) is bool
        and config['timing'] == 'csu-v1',
        'missing revision, profile or timing',
    )
    inputs = {'manifest': digest(data), 'yosys': digest(inventory), 'model': digest(read(MODEL))}

    def source(filename):
        path = (directory / filename).resolve()
        inputs[str(path)] = digest(read(path))
        return str(path)

    loads = [
        dict(name=name, bits=value) for name, values in config['loads'].items() for value in values
    ]
    budget = config.get('budget', 128)
    require(type(budget) is int and 0 <= budget <= 1024 and len(loads) <= 4096, 'probe limit')
    request = dict(
        top=config['top'],
        strict=config['strict'],
        budget=budget,
        loads=loads,
        icl=[source(p) for p in config['icl']],
        bsdl=[dict(entity=b['entity'], path=source(b['path'])) for b in config.get('bsdl', [])],
    )
    model = parse(run([MODEL], tmp, input=json.dumps(request)))
    out = Results()
    require(
        not config.get('opaque', {}).keys() - model['opaque'].keys(), 'unknown opaque interface'
    )
    startup = structure(out, config, model, rtl)
    events = events_for(out, model, config, startup)
    tag = digest(json.dumps([1, inputs, events], sort_keys=True).encode())
    stimulus = tag + '\n'
    for e in events:
        si = e.get('si', '-')
        command = e.get('phase', e['kind'])
        stimulus += (
            f"{e['id']} {command} {e['target']} {e.get('input','-')} "
            f"{e.get('output','-')} {len(si)} {si}\n"
        )
    (tmp / 'stimulus').write_text(stimulus)
    versions = dict(yosys=rtl.get('creator'), python=sys.version.split()[0])
    rows = []
    observed = None
    if args.emit:
        require(not args.emit.exists(), 'output directory already exists')
    if args.bench:
        files = [p.resolve() for p in args.bench]
        versions['iverilog'] = run(['iverilog', '-V'], tmp).splitlines()[0]
        run(['iverilog', '-g2012', '-s', 'bench', '-o', 'sim', *files], tmp)
        run(['vvp', 'sim'], tmp)
        observed = read(tmp / 'observed')
        inputs['bench'] = {str(f): digest(read(f)) for f in files}
    elif args.trace:
        observed = read(args.trace)
    if observed is not None:
        lines = observed.decode().splitlines()
        require(lines and lines[0] == tag, 'stale observation identity')
        require(len(lines) == len(events) + 1, 'truncated or surplus observation')
        rows = [parse(s) for s in lines[1:]]
        require(
            all(type(r['id']) is int and r['id'] == i for i, r in enumerate(rows)),
            'duplicate or out-of-order event',
        )
        inputs['trace'] = digest(observed)
    witnessed = compare(out, model, events, rows, set(config.get('observe', [])))
    rules = {key: out.status(key) for key in RULES}
    status = verdict([*rules.values(), out.status('coverage'), out.status('replay')])
    report = dict(
        id=tag,
        revision=config['revision'],
        request=request,
        inputs=inputs,
        versions=versions,
        rtl_top=config['rtl_top'],
        timing=config['timing'],
        status=status,
        rules=rules,
        coverage=out.status('coverage'),
        replay=out.status('replay'),
        observed=witnessed,
        evidence=out.entries,
        events=events,
        model=model,
    )
    if args.emit:
        args.emit.mkdir()
        (args.emit / 'stimulus').write_text(stimulus)
        if observed is not None:
            (args.emit / 'observed').write_bytes(observed)
        for i, p in enumerate(model['probes']):
            if 'pdl' in p:
                (args.emit / f'probe-{i}.pdl').write_text(p['pdl'])
        (args.emit / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return {FAIL: 1, GAP: 3, PASS: 0, NA: 3}[status]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('--yosys', type=Path, required=True)
    parser.add_argument('--emit', type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--trace', type=Path)
    mode.add_argument('--bench', type=Path, nargs='+')
    args = parser.parse_args()
    try:
        with tempfile.TemporaryDirectory() as tmp:
            return verify(args, Path(tmp))
    except (
        ValueError,
        OSError,
        KeyError,
        TypeError,
        AttributeError,
        RecursionError,
        subprocess.TimeoutExpired,
    ) as exc:
        print(json.dumps(dict(status='invalid', error=str(exc))))
        return 2


if __name__ == '__main__':
    sys.exit(main())
