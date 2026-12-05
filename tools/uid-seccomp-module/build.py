from pathlib import Path
import argparse
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
UPSTREAM = ROOT / 'third_party/fgetpriority'
FG_VERSION = 'v0.0.4'
FG_URL = f'https://github.com/aerath-stuff/fgetpriority/releases/download/{FG_VERSION}/fgetpriority_{FG_VERSION}.zip'
FG_SHA256 = 'a91bf33c9c2d149d72442473957530939cc6100bc20142f574574bbe0c2f01bb'
FG_LIMIT = 256 * 1024
SDK = Path(os.environ.get('ANDROID_SDK_ROOT') or os.environ.get('ANDROID_HOME') or
           str(Path(os.environ.get('LOCALAPPDATA', str(Path.home() / 'AppData/Local'))) / 'Android/Sdk'))
HOST = {'win32': 'windows-x86_64', 'linux': 'linux-x86_64', 'darwin': 'darwin-x86_64'}.get(sys.platform, sys.platform)
CLANG = 'clang++.exe' if sys.platform == 'win32' else 'clang++'
NDK = Path(os.environ.get('ANDROID_NDK_HOME') or str(SDK / 'ndk/27.3.13750724')) / 'toolchains/llvm/prebuilt' / HOST
VERSION = '0.3.1'
VERSION_CODE = 14
DEFAULT_OUTPUT = ROOT / 'build' / VERSION


def upstream_drivers(local_zip):
    if local_zip is None:
        with urllib.request.urlopen(FG_URL, timeout=30) as response:
            data = response.read(FG_LIMIT + 1)
    else:
        with local_zip.open('rb') as archive:
            data = archive.read(FG_LIMIT + 1)
    if hashlib.sha256(data).hexdigest() != FG_SHA256:
        raise ValueError('The fgetpriority release ZIP has an unexpected SHA-256')
    with zipfile.ZipFile(io.BytesIO(data)) as release:
        drivers = {
            name: release.read(name) for name in release.namelist()
            if re.fullmatch(r'ko/android[0-9]+-[0-9]+\.[0-9]+_arm64_fgetpriority\.ko', name)
        }
    if not drivers:
        raise ValueError('The fgetpriority release ZIP contains no arm64 drivers')
    return drivers


def stage_module(module, drivers):
    (module / 'bin').mkdir()
    subprocess.run([
        NDK / 'bin' / CLANG, '--target=aarch64-linux-android33', '-fPIE', '-pie',
        '-O2', '-std=c++17', '-static-libstdc++', '-Wall', '-Wextra', '-Werror',
        '-Wl,-z,max-page-size=16384', '-Wl,-z,relro,-z,now', '-Wl,--strip-all',
        HERE / 'hma_config.cpp', HERE / 'hma_watch.cpp', '-o', module / 'bin/hma-count'
    ], check=True, timeout=90)
    (module / 'module.prop').write_text(
        f'id=hma_plus_plus\nname=HMA++\nversion={VERSION}\nversionCode={VERSION_CODE}\n'
        'author=zeroedx\ndescription=等待统计 HMA 隐藏应用\n', encoding='utf-8', newline='\n')
    (module / 'skip_mount').touch()
    for path in (HERE / 'panel').glob('*.sh'):
        (module / path.name).write_bytes(path.read_bytes().replace(b'\r\n', b'\n'))
    for name in ('customize.sh', 'service.sh'):
        (module / f'fgetpriority-{name}').write_bytes(
            (UPSTREAM / 'module' / name).read_bytes().replace(b'\r\n', b'\n'))
    (module / 'ko').mkdir()
    for path, content in drivers.items():
        (module / path).write_bytes(content)
    (module / 'legal').mkdir()
    shutil.copyfile(ROOT / 'third_party/picojson/LICENSE', module / 'legal/picojson-LICENSE')
    base = module / 'legal/fgetpriority-v0.0.4-source'
    shutil.make_archive(str(base), 'gztar', UPSTREAM)


def main():
    parser = argparse.ArgumentParser(description='Build the HMA++ arm64 module ZIP.')
    parser.add_argument('--module-only', action='store_true', help='Retained for CI compatibility.')
    parser.add_argument('--output', type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument('--fgetpriority-zip', type=Path, help='Use an offline copy of the pinned upstream ZIP.')
    args = parser.parse_args()
    if not (NDK / 'bin' / CLANG).is_file():
        parser.error('Android NDK 27.3.13750724 is required. Set ANDROID_NDK_HOME or ANDROID_SDK_ROOT.')
    build = args.output.resolve()
    build.mkdir(parents=True, exist_ok=True)
    package = build / f'hma-plus-plus-{VERSION}.zip'
    with tempfile.TemporaryDirectory(dir=build) as staging:
        module = Path(staging)
        stage_module(module, upstream_drivers(args.fgetpriority_zip))
        entries = sorted(p for p in module.rglob('*') if p.is_file())
        checksums = module / 'SHA256SUMS'
        checksums.write_text(''.join(
            f'{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(module).as_posix()}\n'
            for path in entries), encoding='ascii', newline='\n')
        with zipfile.ZipFile(package, 'w', zipfile.ZIP_DEFLATED) as archive:
            for path in [*entries, checksums]:
                archive.write(path, path.relative_to(module).as_posix())
    sha = hashlib.sha256(package.read_bytes()).hexdigest()
    package.with_suffix('.zip.sha256').write_text(
        f'{sha}  {package.name}\n', encoding='ascii', newline='\n')
    artifacts = {package.name: {'sha256': sha, 'bytes': package.stat().st_size}}
    (build / 'artifacts.json').write_text(json.dumps(artifacts, indent=2), encoding='utf-8')
    print(json.dumps(artifacts, indent=2))


if __name__ == '__main__':
    main()
