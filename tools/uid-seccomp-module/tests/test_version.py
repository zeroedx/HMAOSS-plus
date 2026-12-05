"""Check module identity, packaging, and release version sources."""
import re
from pathlib import Path

MODULE = Path(__file__).resolve().parent.parent
ROOT = MODULE.parents[1]
PANEL = MODULE / 'panel'
build = (MODULE / 'build.py').read_text(encoding='utf-8')
release = (ROOT / '.github/workflows/release.yml').read_text(encoding='utf-8')
upstream_prop = (ROOT / 'third_party/fgetpriority/module/module.prop').read_text(encoding='utf-8')

version = re.search(r"^VERSION = '([^']+)'$", build, re.M)
assert version and version.group(1) not in release
assert 'tag_name: ${{ github.ref_name }}' not in release
assert "id=hma_plus_plus\\nname=HMA++" in build
assert "author=zeroedx" in build and 'hma-plus-plus-{VERSION}' in build
assert upstream_prop.splitlines()[0] == 'id=fgetpriority'
assert not (PANEL / 'webroot').exists() and not (PANEL / 'action.sh').exists()
assert 'override.description' in (PANEL / 'service.sh').read_text(encoding='utf-8')
print("Module identity and package tests passed")

assert '/data/adb/modules/fgetpriority/module.prop' in (PANEL / 'locale.sh').read_text(encoding='utf-8')
