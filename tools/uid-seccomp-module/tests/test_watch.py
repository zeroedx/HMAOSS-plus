import select
import subprocess
import sys
import tempfile
from pathlib import Path

with tempfile.TemporaryDirectory() as directory:
    data = Path(directory)
    misc = data / 'misc'
    users = data / 'system/users'
    profile = users / '0'
    module = data / 'adb/modules/hma_plus_plus'
    for path in (misc, profile, module):
        path.mkdir(parents=True)
    (module / 'module.prop').write_text('description=initial\n')

    with subprocess.Popen([sys.argv[1], data, module], stdout=subprocess.PIPE) as proc:
        try:
            def refresh():
                assert select.select([proc.stdout], [], [], 3)[0], 'missing refresh'
                assert proc.stdout.readline() == b'refresh\n'

            def idle():
                assert not select.select([proc.stdout], [], [], .45)[0], 'unexpected refresh'

            refresh()
            idle()

            hma = misc / 'hide_my_applist_late'
            hma.mkdir()
            refresh()
            temporary = hma / 'config.json.tmp'
            temporary.write_text('{}')
            idle()
            temporary.rename(hma / 'config.json')
            refresh()

            (hma / 'preset_cache_v2.json').write_text('{}')
            refresh()
            (hma / 'filter_count.json').write_text('{}')
            idle()

            (users.parent / 'packages.xml').write_text('packages')
            refresh()
            (profile / 'package-restrictions.xml').write_text('installed')
            refresh()
            (users / '10.xml').write_text('foreground user')
            refresh()

            metadata = module / 'module.new'
            metadata.write_text('description=refresh')
            metadata.replace(module / 'module.prop')
            idle()

            standalone = module.parent / 'fgetpriority'
            standalone.mkdir()
            refresh()
            (standalone / 'module.prop').write_text('id=fgetpriority')
            refresh()

            (module / 'disable').touch()
            assert proc.wait(timeout=3) == 0
        finally:
            if proc.poll() is None:
                proc.terminate()

print('HMA file event tests passed')
