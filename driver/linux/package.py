#!/usr/bin/env python3
"""Package the glibc build of the driver.

usage: package.py <llvm-readelf> <stripped glibc lib> <output dir> <tag or ''> [<stripped Android lib>]

Writes panvk-mali-g2-linux-<...>.zip, a Vulkan ICD for any arm64 Linux with /dev/mali0. With the Android library also
panvk-mali-g2-droiddeck-<...>.zip, DroidDeck's driver bundle: manifest.json, android/ and linux/. DroidDeck sets its
Mali session up only for a driver from a bundle with a tag it knows, PanVK-<something>.
"""
import hashlib
import json
import os
import re
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = 'libvulkan_panfrost.so'
ICD = 'panfrost_icd.aarch64.json'
BUNDLE_TAG = 'PanVK-Mali-G2'


def git(*args):
    try:
        return subprocess.run(['git', '-C', ROOT, *args], capture_output=True, text=True,
                              check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return ''


def readelf(tool, option, lib):
    return subprocess.run([tool, option, lib], capture_output=True, text=True, check=True).stdout


def needed(tool, lib):
    return re.findall(r'\(NEEDED\).*\[(.+?)\]', readelf(tool, '-d', lib))


def write_zip(path, entries):
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        for name, data in entries:
            z.writestr(name, data)
    print('packaged %s (%.1f MB)' % (path, os.path.getsize(path) / 1e6))


def read(*path):
    with open(os.path.join(*path), 'rb') as f:
        return f.read()


def dump(obj):
    return json.dumps(obj, indent=2) + '\n'


def main():
    if len(sys.argv) not in (5, 6):
        sys.exit(__doc__)
    tool, lib, out_dir, tag = sys.argv[1:5]
    android_lib = sys.argv[5] if len(sys.argv) == 6 else None

    libs = needed(tool, lib)
    if 'libc.so.6' not in libs or {'libc.so', 'liblog.so', 'libnativewindow.so'} & set(libs):
        sys.exit('error: %s is not a glibc build (needs %s)' % (lib, ', '.join(libs)))
    if ' vk_icdGetInstanceProcAddr' not in readelf(tool, '--dyn-syms', lib):
        sys.exit('error: %s exports no vk_icdGetInstanceProcAddr' % lib)
    versions = set(re.findall(r'\bGLIBC_(\d+(?:\.\d+)+)', readelf(tool, '-V', lib)))
    glibc = max(versions, key=lambda v: [int(n) for n in v.split('.')])

    data = read(lib)
    mesa = read(ROOT, 'VERSION').decode().strip()
    patch = re.search(r'#define VK_HEADER_VERSION (\d+)',
                      read(ROOT, 'include', 'vulkan', 'vulkan_core.h').decode()).group(1)
    commit = git('rev-parse', '--short', 'HEAD')
    suffix = '-'.join(p for p in (tag, commit, hashlib.sha256(data).hexdigest()[:8]) if p)
    vulkan = '1.4.%s' % patch
    notice = read(ROOT, 'android', 'NOTICE.txt')

    linux = [
        ('meta.json', dump({
            'schemaVersion': 1,
            'kind': 'linux-vulkan-icd',
            'name': 'PanVK Mali-G2 Linux %s' % suffix,
            'driver': 'panvk',
            'driverVersion': 'Vulkan %s' % vulkan,
            'libraryName': LIB,
            'icd': ICD,
            'libc': 'glibc',
            'minGlibc': glibc,
            'description': 'PanVK for the stock Arm kbase kernel driver, for arm64 Linux with glibc, based on '
                           'Mesa %s.' % mesa,
        })),
        (ICD, dump({'file_format_version': '1.0.1',
                    'ICD': {'library_path': './' + LIB, 'api_version': vulkan}})),
        (LIB, data),
        ('NOTICE.txt', notice),
    ]
    os.makedirs(out_dir, exist_ok=True)
    print('needs glibc %s and %s' % (glibc, ', '.join(libs)))
    write_zip(os.path.join(out_dir, 'panvk-mali-g2-linux-%s.zip' % suffix), linux)

    if not android_lib:
        print('no Android library: no DroidDeck bundle')
        return
    if 'libc.so' not in needed(tool, android_lib):
        sys.exit('error: %s is not an Android build' % android_lib)
    android = [
        ('meta.json', dump({
            'schemaVersion': 1,
            'name': 'PanVK Mali-G2 %s' % suffix,
            'description': 'PanVK for the stock Arm kbase kernel driver, based on Mesa %s.' % mesa,
            'author': 'JimVulkan',
            'packageVersion': '1',
            'vendor': 'Mesa',
            'driverVersion': 'Vulkan %s' % vulkan,
            'minApi': 31,
            'libraryName': LIB,
        })),
        (LIB, read(android_lib)),
        ('NOTICE.txt', notice),
    ]
    bundle = [('manifest.json', dump({
        'package': 'PanVK Mali-G2',
        'version': suffix,
        'tag': BUNDLE_TAG,
        'drivers': {'android': {'path': 'android'}, 'linux': {'path': 'linux'}},
    }))]
    bundle += [('android/' + n, d) for n, d in android]
    bundle += [('linux/' + n, d) for n, d in linux]
    write_zip(os.path.join(out_dir, 'panvk-mali-g2-droiddeck-%s.zip' % suffix), bundle)


if __name__ == '__main__':
    main()
