"""Replay resolved apply groups against the fixed ResetScaleTop contract."""
import hashlib
import json
from pathlib import Path
import re

from local_reset_scale import case_spec


IR = 'tap.INSTRUCTION'
WIDE_TDRS = tuple(f'core.d0000.tdr{i}' for i in range(3))
WIDE_WIDTH = 1000
SPACE = re.compile(r'\s*')


class Inconclusive(ValueError):
    """The exported operations do not establish the physical update."""


def operations(source):
    """Stream pdl_pattern_trace's ordered JSON envelope, buffering one group."""
    decoder = json.JSONDecoder()
    chunk = 65536
    text = source.read(chunk)
    start = re.match(r'\s*\{\s*"binding"\s*:\s*"ResetScaleTop"\s*,\s*"operations"\s*:\s*\[', text)
    if not start:
        raise ValueError('invalid trace or top binding')
    pos = start.end()
    while True:
        pos = SPACE.match(text, pos).end()
        try:
            operation, end = decoder.raw_decode(text, pos)
        except json.JSONDecodeError:
            more = source.read(max(chunk, len(text) - pos))
            if not more:
                raise ValueError('invalid or truncated trace') from None
            text, pos = text[pos:] + more, 0
            continue
        yield operation
        pos = end
        while True:
            pos = SPACE.match(text, pos).end()
            if pos < len(text):
                break
            text, pos = source.read(chunk), 0
            if not text:
                raise ValueError('truncated trace')
        if text[pos] == ']':
            if not re.fullmatch(r'\]\s*\}\s*', text[pos:] + source.read(chunk)) or source.read(1):
                raise ValueError('invalid trace ending')
            return
        if text[pos] != ',':
            raise ValueError('missing trace separator')
        pos += 1


def packed(rows):
    """Collect resolved bits by register as (known mask, value)."""
    values = {}
    seen = {}
    if not isinstance(rows, list):
        raise ValueError('invalid resolved bit list')
    for row in rows:
        if not isinstance(row, list) or len(row) != 3 or not isinstance(row[0], str):
            raise ValueError(f'invalid resolved bit {row}')
        target, bit, value = row
        width = 4 if target == IR else 8 if target.endswith('.value') else 1
        if width == 1 and target in WIDE_TDRS:
            width = WIDE_WIDTH
        if type(bit) is not int or not 0 <= bit < width or value not in ('0', '1', 'x'):
            raise ValueError(f'invalid bit {target}[{bit}]={value}')
        flag = 1 << bit
        if seen.get(target, 0) & flag:
            raise ValueError(f'duplicate bit {target}[{bit}]')
        seen[target] = seen.get(target, 0) | flag
        mask, data = values.get(target, (0, 0))
        values[target] = (mask | (0 if value == 'x' else flag),
                          data | (flag if value == '1' else 0))
    return values


def expected_events(spec):
    if spec.id == 'wide':
        a, b, c = WIDE_TDRS
        x, y, z, replacement = (int(byte * 125, 16) for byte in ('a5', '3c', '96', '5a'))
        for target, value in ((a, x), (b, y), (c, z), (a, replacement)):
            yield 'write', target, value
            yield 'read', target, value
        yield 'read', b, y
        yield 'read', c, z
        return
    for d in range(spec.domains):
        a = f'core.d{d:04}.b00.p00.value'
        b = f'core.d{d:04}.b{spec.banks - 1:02}.p62.value'
        x = 1 + d % 127
        y = 255 - x
        z = 255 if x == 64 else 127 + x
        for target, value in ((a, x), (b, y), (a, z)):
            yield 'write', target, value
            yield 'read', target, value
        yield 'read', b, y
    yield 'read', 'core.d0000.b00.p00.value', 128


class Replay:
    def __init__(self, spec, vendor, explicit):
        self.spec = spec
        self.vendor = vendor
        self.explicit = explicit or vendor
        self.incidental_bits = self.incidental_payload_bits = 0
        self.instruction = None
        # Reassertions fail immediately, so each domain's q bits form a prefix of ones.
        self.depth = bytearray(spec.domains)
        self.open = set()
        self.payload = {}
        self.payload_width = WIDE_WIDTH if spec.id == 'wide' else 8
        self.expected = expected_events(spec)
        self.pending = next(self.expected, None)
        self.ordinal = 0
        self.projection = hashlib.sha256()
        self.reads = self.writes = self.release_applies = 0
        self.sib_changes = self.sib_only_frames = self.retained_loads = 0
        self.frames = self.shifts = 0
        self.min_dr = self.max_dr = 0

    def route(self):
        """Yield target, kind, domain, pre-update storage and held reset in serial order."""
        for d, depth in enumerate(self.depth):
            entrance = f'core.open_d{d:04}'
            yield entrance, 'sib', d, int(entrance in self.open), False
            if entrance not in self.open:
                continue
            domain = f'core.d{d:04}'
            for stage in range(4):
                yield f'{domain}.r{stage}.release', 'release', d, int(stage < depth), stage > depth
            if self.spec.id == 'wide':
                for target in WIDE_TDRS:
                    yield target, 'payload', d, self.payload.get(target, 0), depth < 4
                continue
            for b in range(self.spec.banks):
                bank = f'{domain}.open_b{b:02}'
                yield bank, 'sib', d, int(bank in self.open), depth < 4
                if bank not in self.open:
                    continue
                for p in range(63):
                    leaf = f'{domain}.b{b:02}.open_p{p:02}'
                    yield leaf, 'sib', d, int(leaf in self.open), depth < 4
                    if leaf in self.open:
                        value = f'{domain}.b{b:02}.p{p:02}.value'
                        yield value, 'payload', d, self.payload.get(value, 0), depth < 4

    def event(self, kind, target, value, sample):
        self.ordinal += 1
        expected = self.pending
        if expected is None:
            raise ValueError(f'unexpected {kind} {target}={value}')
        if expected != (kind, target, value):
            raise ValueError(f'event {self.ordinal} expected {expected}, observed {kind} {target}={value}')
        self.pending = next(self.expected, None)
        width = self.payload_width
        record = [self.ordinal, target, f'{width - 1}:0', kind, value, sample,
                  (1 << width) - 1, self.payload[target]]
        self.projection.update((json.dumps(record) + '\n').encode())

    def apply(self, op):
        self.frames += 1
        if op == ['iReset']:
            raise ValueError('extra global reset')
        if (not isinstance(op, dict) or set(op) != {'writes', 'reads', 'apply'}
                or op['apply'] != ['iApply']):
            raise Inconclusive(f'unsupported operation {str(op)[:120]}')
        writes, reads = packed(op['writes']), packed(op['reads'])
        if IR in writes or IR in reads:
            if reads != {IR: (15, 1)}:
                raise ValueError(f'instruction capture expected 0001, observed {reads}')
            if len(writes) != 1 or writes.get(IR) not in ((15, 3), (15, 4)):
                raise ValueError(f'instruction opcode expected 0011 or 0100, observed {writes}')
            self.instruction = writes[IR][1]
            self.shifts += 4
            return
        if self.instruction is None:
            raise ValueError('missing IJTAG instruction')
        changes = []
        captures = []
        missing = None
        length = 0
        for target, kind, d, old, held in self.route():
            width = self.payload_width if kind == 'payload' else 1
            length += width
            full = (1 << width) - 1
            mask, compare = reads.pop(target, (0, 0))
            load_mask, load = writes.pop(target, (0, 0))
            # Tessent compares every visible self-capture, including held q and
            # the old payload on an effective write. Neither fulfills a later read.
            if mask or self.vendor:
                if mask != full or (kind != 'payload' and not self.vendor):
                    raise ValueError(f'unexpected comparison mask {mask:#x} on {target}')
                if compare != old:
                    raise ValueError(f'capture {target} expected {compare}, observed {old}')
                if kind != 'payload':
                    self.incidental_bits += width
                elif self.vendor and load_mask == full and load != old:
                    self.incidental_bits += width
                    self.incidental_payload_bits += width
                else:
                    captures.append((target, compare, old))
            if held:
                if load:
                    raise ValueError(f'{target} held in reset, expected 0, observed load {load}')
                continue
            if load_mask != full:
                missing = missing or target
            elif old == load:
                self.retained_loads += 1
            elif kind == 'release' and old:
                raise ValueError(f'reassertion of {target}, expected 1, observed 0')
            else:
                changes.append((target, kind, d, load))
        if writes or reads:
            raise ValueError(f'off-route access to {next(iter(writes or reads))}')
        if missing:
            raise Inconclusive(f'unknown or omitted active load for {missing}')
        self.min_dr = min(self.min_dr or length, length)
        self.max_dr = max(self.max_dr, length)
        self.shifts += length

        # Only the old route participated. A closing gate cannot suppress its child's update.
        updates = sum(kind == 'payload' for _, kind, _, _ in changes)
        if self.vendor and self.spec.id == 'wide' and captures:
            # Every wide comparison was checked above. Only one required read can
            # be witnessed per stable scan, never during reset or a sibling write.
            count = len(captures)
            if self.depth[0] < 4 or updates:
                captures.clear()
            elif self.pending is None:
                raise ValueError('unexpected read of wide payloads')
            else:
                captures = [row for row in captures if row[0] == self.pending[1]]
            incidental = (count - len(captures)) * self.payload_width
            self.incidental_bits += incidental
            self.incidental_payload_bits += incidental
        events = len(captures) + updates
        if events > 1:
            raise ValueError('merged payload events have no established order')
        if self.explicit:
            # Each domain has four dedicated releases. The sole wide domain starts at zero.
            for target, kind, d, _ in changes:
                if kind == 'release' and (events or self.ordinal != 7 * d):
                    raise ValueError(f'explicit release {target} expected alone after {7 * d} '
                                     f'events, observed after {self.ordinal} with {events} in frame')
        for target, compare, sample in captures:
            self.event('read', target, compare, sample)
            self.reads += 1
        released = written = False
        for target, kind, d, load in changes:
            if kind == 'release':
                self.depth[d] += 1
                released = True
            elif kind == 'sib':
                self.open.symmetric_difference_update((target,))
                self.sib_changes += 1
            else:
                self.payload[target] = load
                self.event('write', target, load, None)
                self.writes += 1
                written = True
        self.release_applies += released
        self.sib_only_frames += bool(changes) and not (released or written or captures)

    def finish(self):
        missing = self.pending
        if missing:
            raise ValueError(f'missing event {self.ordinal + 1} expected {missing}')
        if min(self.depth) != 4:
            raise ValueError('unreleased reset')
        # Every other payload remained at its reset value, including when off-route.
        final = {name: value for kind, name, value in expected_events(self.spec) if kind == 'write'}
        if self.payload != final:
            raise ValueError('final payload state mismatch')
        return dict(projection_sha256=self.projection.hexdigest(), domains=len(self.depth),
                    targets=len(self.payload), writes=self.writes, reads=self.reads,
                    incidental_compared_bits=self.incidental_bits,
                    incidental_payload_bits=self.incidental_payload_bits,
                    compared_bits=self.reads * self.payload_width,
                    releases=sum(self.depth), reassertions=0,
                    release_applies=self.release_applies, frames=self.frames, shifts=self.shifts,
                    min_length=min(self.min_dr, 4), max_length=max(self.max_dr, 4),
                    min_dr=self.min_dr, max_dr=self.max_dr, sib_changes=self.sib_changes,
                    sib_only_frames=self.sib_only_frames, retained_loads=self.retained_loads,
                    open_sibs=sorted(self.open), instruction=self.instruction)


def check_schedule(case: Path, trace_file: Path, *, vendor=False, explicit=False) -> dict:
    replay = Replay(case_spec(case.name.removeprefix('test_')), vendor, explicit)
    with trace_file.open() as source:
        groups = operations(source)
        if next(groups, None) != ['iReset']:
            raise ValueError('missing initial global reset')
        try:
            for group in groups:
                replay.apply(group)
            return replay.finish()
        except ValueError as error:
            raise type(error)(f'frame {replay.frames}, instruction={replay.instruction}, '
                              f'open={sorted(replay.open)}, released depth r0..r3='
                              f'{list(replay.depth)}: {error}') from error
