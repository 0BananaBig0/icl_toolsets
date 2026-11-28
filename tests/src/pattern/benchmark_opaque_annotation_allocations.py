#!/usr/bin/env python3
"""Compare payload allocations for rejected opaque notes and inert controls."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

from benchmark_opaque_child_raw import model


def measure(binary, output):
    binary = binary.resolve()
    output.mkdir(parents=True, exist_ok=True)
    rows = []
    with tempfile.TemporaryDirectory(prefix='opaque-note-counter-') as folder:
        source, library = Path(folder)/'counter.cc', Path(folder)/'counter.so'
        source.write_text(r'''
#include <cstdio>
#include <cstdlib>
#include <new>
static unsigned long count = 0;
static std::size_t threshold = 0;
__attribute__((constructor)) static void Start() {
  if (const char* value = std::getenv("ANNOTATION_COUNTER_BYTES")) {
    threshold = std::strtoull(value, nullptr, 10);
  }
}
void* operator new(std::size_t size) {
  if (threshold && size >= threshold) ++count;
  if (void* memory = std::malloc(size)) return memory;
  throw std::bad_alloc();
}
__attribute__((destructor)) static void Report() {
  std::fprintf(stderr, "annotation_payload_allocations=%lu\n", count);
}
''')
        subprocess.run(['c++','-std=c++17','-fPIC','-shared','-O2',str(source),
                        '-o',str(library)],check=True)
        for bits in (1048577,4194304):
            reference = None
            for recognized in (False,True):
                case = output/(str(bits)+('-recognized' if recognized else '-inert'))
                case.mkdir(exist_ok=True)
                icl,pdl,result,metric = [case/name for name in
                                          ('source.icl','source.pdl','result.pdl','time.txt')]
                prefix = 'modeled' if recognized else 'ignored'
                icl.write_text(model())
                pdl.write_text('iPDLLevel 1; iProcsForModule Top; iReset; '
                               'iWrite head 5; iWrite tail 19; iApply; '
                               'iScan client 16 -si 0b1010000000010011 -stable; iApply\n'
                               'iNote -comment {'+prefix+' opaque child raw history '
                               'client child.local 0b'+'x'*bits+'}\n'
                               'iNote [iGetReadData client -bin]\n')
                command = [str(binary),'--icl',str(icl),'--pdl',str(pdl),
                           '--top_module','Top','--output',str(result),'--model_readback']
                start = time.monotonic()
                process = subprocess.run(['/usr/bin/time','-f','%e %M','-o',str(metric),
                                          'env','LD_PRELOAD='+str(library),
                                          'ANNOTATION_COUNTER_BYTES='+str(bits),*command],
                                         capture_output=True,text=True,timeout=30)
                elapsed = time.monotonic()-start
                (case/'stdout.log').write_text(process.stdout)
                (case/'stderr.log').write_text(process.stderr)
                if process.returncode:
                    raise RuntimeError(process.stdout+process.stderr)
                matches = re.findall(r'^annotation_payload_allocations=(\d+)$',process.stderr,re.M)
                if len(matches)!=1:
                    raise RuntimeError('native allocation counter missing or ambiguous')
                data = result.read_text()
                if 'iNote 0b101xxxxxxxx10011\n' not in data:
                    raise RuntimeError('actual root observation differs')
                canonical = data.replace('ignored opaque child raw history ',
                                         'modeled opaque child raw history ')
                if reference is None:
                    reference = canonical
                elif reference != canonical:
                    raise RuntimeError('matched inert and rejected annotation outputs differ')
                seconds,rss = metric.read_text().split()
                if elapsed>10 or int(rss)>512*1024:
                    raise RuntimeError('annotation process exceeds10s/512MiB')
                rows.append(dict(bits=bits,recognized=recognized,
                                 payload_allocations=int(matches[0]),command=command,
                                 wall_seconds=elapsed,time_seconds=float(seconds),rss_kib=int(rss),
                                 pdl_bytes=pdl.stat().st_size,
                                 pdl_sha256=hashlib.sha256(pdl.read_bytes()).hexdigest(),
                                 output_sha256=hashlib.sha256(result.read_bytes()).hexdigest()))
    excess = [rows[i+1]['payload_allocations']-rows[i]['payload_allocations']
              for i in (0,2)]
    report = dict(binary=str(binary),binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
                  runs=rows,excess_payload_allocations=excess,within_bound=all(x==0 for x in excess))
    (output/'results.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(dict(excess_payload_allocations=excess,within_bound=report['within_bound'])),flush=True)
    if not report['within_bound']:
        raise RuntimeError('rejected annotation adds payload-sized parser allocations')
    return report


if __name__=='__main__':
    measure(Path(sys.argv[1]),Path(sys.argv[2]))
