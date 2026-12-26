"""Run one prepared reference-only bundle on the EDA host."""
import hashlib
import json
from pathlib import Path
import resource
import subprocess
import sys
import time


def digest(path):
    result = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            result.update(chunk)
    return result.hexdigest()


def files(root):
    result = {}
    if not root.is_dir() or root.is_symlink():
        raise ValueError('missing or linked directory ' + str(root))
    for path in sorted(root.rglob('*')):
        if path.is_symlink() or not (path.is_file() or path.is_dir()):
            raise ValueError('invalid artifact ' + str(path))
        if path.is_file():
            result[str(path.relative_to(root))] = [digest(path), path.stat().st_size]
    return result


def save(path, data):
    temp = path.with_suffix('.tmp')
    with temp.open('x') as stream:
        json.dump(data, stream, indent=2, sort_keys=True)
        stream.write('\n')
    temp.replace(path)


def load(path):
    return json.loads(path.read_text())


def launch(bundle, tessent):
    request = load(bundle / 'request.json')
    before = files(bundle)
    del before['request.json']
    oracle = Path(__file__).with_name('tessent_oracle.py').resolve()
    if (request['files'] != before or request['oracle'] != digest(oracle)
            or request['launcher'] != digest(Path(__file__))
            or request['stage'] not in ('T1', 'T2') or request['seconds'] <= 0):
        raise ValueError('changed or stale vendor bundle')
    limit = request['memory_mib'] * 1024**2
    resource.setrlimit(resource.RLIMIT_AS, (limit, limit))
    command = [sys.executable, '-B', str(oracle), 'run', '--output', str(bundle),
               '--tessent', str(tessent), '--timeout', str(request['seconds'])]
    start = time.time()
    with (bundle / 'runner.log').open('xb') as log:
        code = subprocess.call(command, stdout=log, stderr=subprocess.STDOUT)
    usage = resource.getrusage(resource.RUSAGE_CHILDREN)
    end = time.time()
    save(bundle / 'launch.json', dict(request=request, command=command, cwd=str(Path.cwd()),
         start=start, end=end, wall_s=end-start, exit_code=code, peak_kib=usage.ru_maxrss,
         cpu_s=usage.ru_utime+usage.ru_stime, files=files(bundle)))
    return code


if __name__ == '__main__':
    sys.exit(launch(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).absolute()))
