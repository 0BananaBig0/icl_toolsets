"""Construct and preflight hierarchical local-reset inputs without tool execution."""

from dataclasses import asdict, dataclass
import hashlib
import json
from pathlib import Path
import shutil
from typing import Iterable, Iterator


CASES = {
    "hundreds": (1, 4),
    "thousands": (1, 20),
    "ten_thousands": (10, 20),
    "hundred_thousands": (100, 20),
    "millions": (1000, 20),
}
EXAMPLES = {
    "d05": (5, 20),
    "d20": (20, 20),
    "d39": (39, 20),
    "wide": (1, 0),
}
HOUR = {"hour": (345, 2)}


@dataclass(frozen=True)
class CaseSpec:
    id: str
    domains: int
    banks: int
    top: str = "ResetScaleTop"
    binding: str = "AccessProbe"


def case_spec(case_id: str) -> CaseSpec:
    return CaseSpec(case_id, *(CASES | EXAMPLES | HOUR)[case_id])


@dataclass(frozen=True)
class Element:
    path: str
    role: str
    width: int
    reset: str | None  # Nearest control, or global reset.
    selectors: tuple[str, ...]
    position: int  # Zero-based in the immediately enclosing serial segment.
    default: int = 0


@dataclass(frozen=True)
class InventorySummary:
    sibs: int
    payloads: int
    resets: int
    total: int
    bits: int

    def __post_init__(self):
        if 1000 * self.resets < self.total:
            raise ValueError("reset density below one per thousand")


def inventory(spec: CaseSpec) -> Iterator[Element]:
    for d in range(spec.domains):
        prefix = f"core.d{d:04d}"
        entrance = f"core.open_d{d:04d}"
        yield Element(entrance, "sib", 1, None, (), d)
        reset = None
        for stage in range(4):
            path = f"{prefix}.r{stage}.release"
            yield Element(path, "reset", 1, reset, (entrance,), stage)
            reset = path
        if spec.id == "wide":
            for i in range(3):
                yield Element(f"{prefix}.tdr{i}", "payload", 1000, reset, (entrance,), 4 + i)
            continue
        for b in range(spec.banks):
            bank = f"{prefix}.b{b:02d}"
            gate = f"{prefix}.open_b{b:02d}"
            yield Element(gate, "sib", 1, reset, (entrance,), 4 + b)
            for p in range(63):
                sib = f"{bank}.open_p{p:02d}"
                yield Element(sib, "sib", 1, reset, (entrance, gate), p)
                yield Element(f"{bank}.p{p:02d}.value", "payload", 8, reset,
                              (entrance, gate, sib), 0)


def audit_inventory(spec: CaseSpec, elements: Iterable[Element]) -> InventorySummary:
    """Check the canonical serial order, including every identity and reset edge."""
    stream = iter(elements)
    counts = dict(sib=0, payload=0, reset=0)
    bits = 0

    def check(path, role, reset, parents, position, width=1):
        nonlocal bits
        item = next(stream, None)
        if (item is None or item.path != path or item.role != role or
                item.width != width or item.default or
                item.reset != reset or item.selectors != parents or item.position != position):
            raise ValueError(f"invalid inventory at {path}, got {item}")
        counts[role] += 1
        bits += item.width

    for d in range(spec.domains):
        domain = "d%04d" % d
        root = "core." + domain
        outer = ("core.open_" + domain,)
        check(outer[0], "sib", None, (), d)
        chain = [root + ".r%d.release" % i for i in range(4)]
        for i, path in enumerate(chain):
            check(path, "reset", chain[i-1] if i else None, outer, i)
        if spec.id == "wide":
            for position, name in enumerate(("tdr0", "tdr1", "tdr2"), 4):
                check(root + "." + name, "payload", chain[3], outer, position, 1000)
            continue
        for b in range(spec.banks):
            bank = root + ".b%02d" % b
            inner = outer + (root + ".open_b%02d" % b,)
            check(inner[-1], "sib", chain[3], outer, b + 4)
            for p in range(63):
                route = inner + (bank + ".open_p%02d" % p,)
                check(route[-1], "sib", chain[3], inner, p)
                check(bank + ".p%02d.value" % p, "payload", chain[3], route, 0, 8)
    if next(stream, None) is not None:
        raise ValueError("unexpected trailing inventory")
    return InventorySummary(counts["sib"], counts["payload"], counts["reset"],
                            sum(counts.values()), bits)


BSDL = Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/access_link/simple.bsdl"
FILES = ("network.icl", "model.bsdl", "events.jsonl", "explicit.pdl", "implicit.pdl")


def write_network(spec: CaseSpec, destination: Path) -> None:
    wide = spec.id == "wide"
    with destination.open("w", encoding="ascii", newline="\n") as out:
        def begin(name):
            prefix = "ijtag_" if wide and name == "Domain" else ""
            out.write(f"Module {name} {{\n"
                      "  ScanInPort si; SelectPort sel; TCKPort tck;\n"
                      f"  CaptureEnPort {prefix}ce; ShiftEnPort {prefix}se; UpdateEnPort {prefix}ue;\n"
                      "  ResetPort ijtag_reset;\n")

        def instance(name, module, source, select, reset):
            port = "ijtag_" if wide and module == "Domain" else ""
            net = "ijtag_" if wide and module == "ResetStage" else ""
            out.write(f"  Instance {name} Of {module} {{\n"
                      f"    InputPort si = {source}; InputPort sel = {select};\n"
                      f"    InputPort {port}ce = {net}ce; InputPort {port}se = {net}se; "
                      f"InputPort {port}ue = {net}ue;\n"
                      f"    InputPort tck = tck; InputPort ijtag_reset = {reset};\n")
            if module == "Domain":
                out.write("    InputPort trst = trst;\n")
            out.write("  }\n")

        def segment(module, names, source):
            for name in names:
                gate = "open_" + name
                out.write(f"  ScanRegister {gate} {{ ScanInSource {source}; "
                          f"CaptureSource {gate}; ResetValue 1'b0; }}\n"
                          f"  LogicSignal sel_{name} {{ sel & {gate}; }}\n")
                # The domain's only ResetPort serves selectors or wide TDRs. Its source
                # exits at r3 and re-enters here. The stages use a separate TRST.
                reset = name + ".ijtag_to_reset" if module == "Domain" else "ijtag_reset"
                instance(name, module, gate, "sel_" + name, reset)
                source = "route_" + name
                out.write(f"  ScanMux {source} SelectedBy {gate} {{ "
                          f"1'b0: {gate}; 1'b1: {name}.so; }}\n")
            out.write(f"  ScanOutPort so {{ Source {source}; }}\n")

        if not wide:
            begin("Leaf")
            out.write("  ScanRegister value[7:0] { ScanInSource si; CaptureSource value; "
                      "ResetValue 8'b00000000; }\n"
                      "  ScanOutPort so { Source value[0]; }\n}\n")
            begin("Bank")
            segment("Leaf", (f"p{p:02d}" for p in range(63)), "si")
            out.write("}\n")
        begin("ResetStage")
        out.write("  ScanRegister release { ScanInSource si; CaptureSource release; "
                  "ResetValue 1'b0; }\n"
                  "  DataMux force_reset SelectedBy release { 1'b0: 1'b1; 1'b1: ijtag_reset; }\n"
                  "  ToResetPort ijtag_to_reset { Source force_reset; }\n"
                  "  ScanOutPort so { Source release; }\n}\n")
        begin("Domain")
        out.write("  TRSTPort trst;\n")
        si, rst = "si", "~trst"
        for i in range(4):
            instance(f"r{i}", "ResetStage", si, "sel", rst)
            si, rst = f"r{i}.so", f"r{i}.ijtag_to_reset"
        out.write(f"  ToResetPort ijtag_to_reset {{ Source {rst}; }}\n")
        if wide:
            for i in range(3):
                out.write(f"  ScanRegister tdr{i}[999:0] {{ ScanInSource {si}; "
                          f"CaptureSource tdr{i}; ResetValue 1000'b{'0' * 1000}; }}\n")
                si = f"tdr{i}[0]"
            out.write(f"  ScanOutPort so {{ Source {si}; }}\n")
        else:
            segment("Bank", (f"b{b:02d}" for b in range(spec.banks)), si)
        out.write("}\n")
        begin("Network")
        out.write("  TRSTPort trst;\n")
        segment("Domain", (f"d{d:04d}" for d in range(spec.domains)), "si")
        out.write("  ScanInterface client { Port si; Port so; Port sel; "
                  "Port ce; Port se; Port ue; Port tck; }\n}\n"
                  f"Module {spec.top} {{\n"
                  "  TRSTPort TRST;\n"
                  "  Instance core Of Network { InputPort ijtag_reset = ~TRST; "
                  "InputPort trst = TRST; }\n"
                  "  AccessLink tap Of STD_1149_1_2001 {\n"
                  f"    BSDLEntity {spec.binding};\n"
                  "    IJTAG_ON { ScanInterface { core.client; } }\n"
                  "    IJTAG_OFF { ScanInterface { core.client; } }\n"
                  "  }\n}\n")


@dataclass(frozen=True)
class Event:
    ordinal: int
    domain: int
    target: str
    kind: str
    width: int
    value: int
    mask: int
    apply: int  # Functional group, excluding explicit releases.


def functional_events(spec: CaseSpec) -> Iterator[Event]:
    if spec.id == "wide":
        writes = ((0, "a5"), (1, "3c"), (2, "96"), (0, "5a"))
        operations = [(tdr, byte, kind) for tdr, byte in writes for kind in ("write", "read")]
        operations.extend(((1, "3c", "read"), (2, "96", "read")))
        for ordinal, (tdr, byte, kind) in enumerate(operations, 1):
            yield Event(ordinal, 0, f"core.d0000.tdr{tdr}", kind, 1000,
                        int(byte * 125, 16), (1 << 1000) - 1, ordinal)
        return
    ordinal = 0
    for d in range(spec.domains):
        prefix = f"core.d{d:04d}"
        a = prefix + ".b00.p00.value"
        b = f"{prefix}.b{spec.banks - 1:02d}.p62.value"
        x = 1 + d % 127
        y = 255 - x
        z = 128 + d % 127
        for target, value in ((a, x), (b, y), (a, 255 if z == y else z)):
            for kind in ("write", "read"):
                ordinal += 1
                yield Event(ordinal, d, target, kind, 8, value, 255, ordinal)
        ordinal += 1
        yield Event(ordinal, d, b, "read", 8, y, 255, ordinal)
    yield Event(ordinal + 1, 0, "core.d0000.b00.p00.value", "read", 8, 128, 255, ordinal + 1)


def _hashes(directory):
    hashes = {}
    for name in FILES:
        digest = hashlib.sha256()
        with (directory / name).open("rb") as stream:
            while chunk := stream.read(65536):
                digest.update(chunk)
        hashes[name] = digest.hexdigest()
    return hashes


def write_inputs(spec: CaseSpec, directory: Path) -> None:
    directory.mkdir(parents=True)
    write_network(spec, directory / "network.icl")
    shutil.copyfile(BSDL, directory / "model.bsdl")
    with ((directory / "events.jsonl").open("w", encoding="ascii", newline="\n") as events,
          (directory / "explicit.pdl").open("w", encoding="ascii", newline="\n") as explicit,
          (directory / "implicit.pdl").open("w", encoding="ascii", newline="\n") as implicit):
        header = f"iPDLLevel 0\niProcsForModule {spec.top}\niReset\n"
        explicit.write(header)
        implicit.write(header)
        for event in functional_events(spec):
            events.write(json.dumps(asdict(event)) + "\n")
            if event.ordinal == 7 * event.domain + 1:
                for i in range(4):
                    explicit.write(f"iWrite core.d{event.domain:04d}.r{i}.release 0b1\niApply\n")
            group = f"i{event.kind.title()} {event.target} 0b{event.value:0{event.width}b}\niApply\n"
            explicit.write(group)
            implicit.write(group)
    manifest = dict(asdict(spec), sha256=_hashes(directory))
    (directory / "case.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="ascii",
                                         newline="\n")


class _Source:
    """Read one exact line of the fixed construction grammar at a time."""

    def __init__(self, stream):
        self.stream = stream
        self.line = 0

    def expect(self, text=None):
        self.line += 1
        actual = self.stream.readline()
        expected = "" if text is None else text + "\n"
        if actual != expected:
            name = Path(self.stream.name).name
            raise ValueError(f"{name}:{self.line} expected {expected!r}, got {actual!r}")


def _audit_network(spec, src):
    check = src.expect
    wide = spec.id == "wide"

    def ports(module):
        check(f"Module {module} {{")
        check("  ScanInPort si; SelectPort sel; TCKPort tck;")
        if wide and module == "Domain":
            check("  CaptureEnPort ijtag_ce; ShiftEnPort ijtag_se; UpdateEnPort ijtag_ue;")
        else:
            check("  CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue;")
        check("  ResetPort ijtag_reset;")

    def child(path, module, si, sel, rst):
        check(f"  Instance {path} Of {module} {{")
        check(f"    InputPort si = {si}; InputPort sel = {sel};")
        if wide and module == "Domain":
            check("    InputPort ijtag_ce = ce; InputPort ijtag_se = se; InputPort ijtag_ue = ue;")
        elif wide and module == "ResetStage":
            check("    InputPort ce = ijtag_ce; InputPort se = ijtag_se; InputPort ue = ijtag_ue;")
        else:
            check("    InputPort ce = ce; InputPort se = se; InputPort ue = ue;")
        check(f"    InputPort tck = tck; InputPort ijtag_reset = {rst};")
        if module == "Domain":
            check("    InputPort trst = trst;")
        check("  }")

    def chain(module, pattern, length, first):
        for i in range(length):
            name = pattern % i
            previous = "route_" + (pattern % (i - 1)) if i else first
            check(f"  ScanRegister open_{name} {{ ScanInSource {previous}; "
                  f"CaptureSource open_{name}; ResetValue 1'b0; }}")
            check(f"  LogicSignal sel_{name} {{ sel & open_{name}; }}")
            reset = f"{name}.ijtag_to_reset" if module == "Domain" else "ijtag_reset"
            child(name, module, "open_" + name, "sel_" + name, reset)
            check(f"  ScanMux route_{name} SelectedBy open_{name} {{ "
                  f"1'b0: open_{name}; 1'b1: {name}.so; }}")
        check("  ScanOutPort so { Source route_%s; }" % (pattern % (length - 1)))

    if not wide:
        ports("Leaf")
        check("  ScanRegister value[7:0] { ScanInSource si; CaptureSource value; ResetValue 8'b00000000; }")
        check("  ScanOutPort so { Source value[0]; }")
        check("}")
        ports("Bank")
        chain("Leaf", "p%02d", 63, "si")
        check("}")
    ports("ResetStage")
    check("  ScanRegister release { ScanInSource si; CaptureSource release; ResetValue 1'b0; }")
    # With q=0 assert for both parent levels, with q=1 pass both levels.
    check("  DataMux force_reset SelectedBy release { 1'b0: 1'b1; 1'b1: ijtag_reset; }")
    check("  ToResetPort ijtag_to_reset { Source force_reset; }")
    check("  ScanOutPort so { Source release; }")
    check("}")
    ports("Domain")
    check("  TRSTPort trst;")
    child("r0", "ResetStage", "si", "sel", "~trst")
    for i in (1, 2, 3):
        child(f"r{i}", "ResetStage", f"r{i-1}.so", "sel", f"r{i-1}.ijtag_to_reset")
    check("  ToResetPort ijtag_to_reset { Source r3.ijtag_to_reset; }")
    if wide:
        for i, source in enumerate(("r3.so", "tdr0[0]", "tdr1[0]")):
            check(f"  ScanRegister tdr{i}[999:0] {{ ScanInSource {source}; "
                  f"CaptureSource tdr{i}; ResetValue 1000'b{0:01000b}; }}")
        check("  ScanOutPort so { Source tdr2[0]; }")
    else:
        chain("Bank", "b%02d", spec.banks, "r3.so")
    check("}")
    ports("Network")
    check("  TRSTPort trst;")
    chain("Domain", "d%04d", spec.domains, "si")
    check("  ScanInterface client { Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; }")
    check("}")
    check("Module ResetScaleTop {")
    check("  TRSTPort TRST;")
    check("  Instance core Of Network { InputPort ijtag_reset = ~TRST; InputPort trst = TRST; }")
    check("  AccessLink tap Of STD_1149_1_2001 {")
    check("    BSDLEntity AccessProbe;")
    for instruction in ("IJTAG_ON", "IJTAG_OFF"):
        check(f"    {instruction} {{ ScanInterface {{ core.client; }} }}")
    check("  }")
    check("}")
    check()


def _audit_programs(spec, events, explicit, implicit):
    for source in explicit, implicit:
        source.expect("iPDLLevel 0")
        source.expect("iProcsForModule ResetScaleTop")
        source.expect("iReset")

    def group(number, domain, path, kind, value, width=8):
        events.expect(json.dumps(dict(ordinal=number, domain=domain, target=path, kind=kind,
                                      width=width, value=value, mask=2**width - 1, apply=number)))
        for source in explicit, implicit:
            command = "iRead" if kind == "read" else "iWrite"
            source.expect(f"{command} {path} 0b{value:0{width}b}")
            source.expect("iApply")

    for d in range(spec.domains):
        prefix = "core.d%04d." % d
        for stage in range(4):
            explicit.expect(f"iWrite {prefix}r{stage}.release 0b1")
            explicit.expect("iApply")
        if spec.id == "wide":
            held = {}
            writes = {1: 0xa5, 3: 0x3c, 5: 0x96, 7: 0x5a}
            for i, tdr in enumerate((0, 0, 1, 1, 2, 2, 0, 0, 1, 2), 1):
                if i in writes:
                    held[tdr] = int.from_bytes(bytes([writes[i]]) * 125, "big")
                group(i, d, prefix + f"tdr{tdr}", "write" if i in writes else "read", held[tdr], 1000)
            continue
        a = prefix + "b00.p00.value"
        b = prefix + "b%02d.p62.value" % (spec.banks - 1)
        offset = d % 127
        x, y, z = offset + 1, 254 - offset, 255 if offset == 63 else offset + 128
        for i, (path, value) in enumerate(((a, x), (a, x), (b, y), (b, y),
                                            (a, z), (a, z), (b, y)), 1):
            group(7 * d + i, d, path, "write" if i in (1, 3, 5) else "read", value)
    if spec.id != "wide":
        group(7 * spec.domains + 1, 0, "core.d0000.b00.p00.value", "read", 128)
    for source in events, explicit, implicit:
        source.expect()


def audit_inputs(directory: Path) -> InventorySummary:
    if directory.is_symlink():
        raise ValueError(f"unexpected input symlink {directory}")
    for path in directory.iterdir():
        if path.name not in (*FILES, "case.json") or path.is_symlink() or not path.is_file():
            raise ValueError(f"unexpected input {path}")
    manifest = json.loads((directory / "case.json").read_text(encoding="ascii"))
    spec = case_spec(manifest["id"])
    if (directory / "model.bsdl").read_bytes() != BSDL.read_bytes():
        raise ValueError("model.bsdl differs from AccessProbe fixture")
    with (directory / "network.icl").open(encoding="ascii", newline="") as network:
        _audit_network(spec, _Source(network))
    with ((directory / "events.jsonl").open(encoding="ascii", newline="") as events,
          (directory / "explicit.pdl").open(encoding="ascii", newline="") as explicit,
          (directory / "implicit.pdl").open(encoding="ascii", newline="") as implicit):
        _audit_programs(spec, _Source(events), _Source(explicit), _Source(implicit))
    if manifest != dict(asdict(spec), sha256=_hashes(directory)):
        raise ValueError("case.json metadata or input hash mismatch")
    return audit_inventory(spec, inventory(spec))
