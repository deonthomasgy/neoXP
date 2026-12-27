# SPDX-License-Identifier: GPL-2.0-or-later
"""Parse host window and resource listings for shell regression tests."""
import re

def tops(text):
    """The window lists of a log: one list of dicts per tops= step, with the foreground id."""
    lists = []
    for line in text.split('\n'):
        if match := re.match(r'NEO98 HOST tops foreground=([0-9a-f]+)', line):
            lists.append({'foreground': match[1], 'windows': []})
        elif match := re.match(r'NEO98 HOST top id=([0-9a-f]+) visible=(\d) frame=(-?\d+),(-?\d+),(-?\d+),(-?\d+) '
                               r'style=([0-9a-f]+) process=(\d+) props=(\d) class=(.*?) title=(.*)$', line):
            if lists:
                lists[-1]['windows'].append({
                    'id': match[1], 'visible': match[2] == '1', 'frame': [int(match[i]) for i in range(3, 7)],
                    'style': int(match[7], 16), 'process': int(match[8]), 'props': match[9] == '1',
                    'class': match[10], 'title': match[11]})
    return lists


def window(listing, name):
    return next((w for w in listing['windows'] if w['class'] == name), None)


def check_resources(samples):
    if any(s['processes'] != 1 or s['menus'] != 0 for s in samples):
        raise AssertionError('A child or menu survived its close')
    if len(samples) < 4:
        return
    # Compare equivalent idle points after the first two runs have loaded
    # shared libraries, initialized GDI caches and started XP shell workers.
    # The last painted window can be destroyed before or after USER
    # reuses its screen DC. Only an unleased cache entry is free. It
    # accounts for the DC plus its private bitmap, brush, font and pen
    # (Gdi::CreateCompatibleDC). Count leased DCs and all other handles.
    steady = [dict(s, active_gdi=s['gdi'] - 5*s['idle_dcs']) for s in samples[2:]]
    cache = [s['idle_dcs'] for s in steady]
    if max(cache) - min(cache) > 1 or any(s['active_gdi'] < 0 for s in steady):
        raise AssertionError(f'Unexpected screen DC cache after close: {cache}')
    for key, allowance in [('windows', 0), ('active_gdi', 0), ('kernel', 0), ('threads', 1),
                           ('heap_bytes', 0), ('committed_pages', 16)]:
        values = [s[key] for s in steady]
        if values[-1] - min(values) > allowance or all(b > a for a, b in zip(values, values[1:])):
            raise AssertionError(f'Repeated growth in {key} after close: {values}')
    print('Idle counts ' + ', '.join(f'{key}={steady[-1][key]}' for key in
          ('windows', 'gdi', 'idle_dcs', 'active_gdi', 'kernel', 'threads', 'heap_bytes', 'committed_pages')),
          flush=True)
