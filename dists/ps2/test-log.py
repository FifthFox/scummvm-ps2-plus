#!/usr/bin/env python3
# ScummVMM tester log: turns PROF-<DEVICE>.TXT files from profiler builds
# and bug reports into dists/ps2/test-log.json, and writes the generated
# scoreboard, open spots and bug tables into TESTING.md and the tester credits into README.md.
#
#   test-log.py add-prof FILE... [--tester NAME | --anonymous] [--console MODEL] [--device DEV] [--games "A;B"]
#   test-log.py add-bug --tester NAME --title TEXT --game GAME --device DEV --kind game|engine|original [--status open|fixed|confirmed|wontfix] [--date YYYY-MM-DD] [--notes TEXT]
#   test-log.py set-bug ID --status STATUS [--kind KIND] [--notes TEXT]
#   test-log.py reset-bugs      (at a launch: empties the bug list and medals)
#   test-log.py render
#   test-log.py show
#
# Game time counts only while a game runs (from the log's "game:" line to
# "game ended"), and leaves out any stretch of more than 10 minutes with no
# button press or stick push. Logs from before r5 have neither marker, so
# their game time is estimated from game activity (open files, file reads,
# video frames) with the same 10-minute rule.
#
# Each start of ScummVMM begins a new run in the log. A file sent twice adds
# only its new runs; a run that has grown since (the file was sent mid-
# session) replaces the shorter copy.
#
# The data file is a summary, not a copy of the logs: per run the tester,
# console, device, build, minutes per game and temperature summary. Dates,
# times and readings are not kept. The hashes only recognise a file that is
# sent again.
#
# This program is free software; you can redistribute it and/or modify it
# under the terms of the GNU General Public License as published by the Free
# Software Foundation; either version 2 of the License, or (at your option)
# any later version.

import argparse
import bisect
import csv
import datetime
import hashlib
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
DATA = os.path.join(ROOT, 'dists', 'ps2', 'test-log.json')
TESTING = os.path.join(ROOT, 'TESTING.md')
README = os.path.join(ROOT, 'README.md')

IDLE_LIMIT_MS = 10 * 60 * 1000
ANON = 'Anonymous'
# A fixed bug earns its tester a medal: 'game' if it affected one game,
# 'engine' if it was in ScummVMM itself and could affect several (menus,
# saving, picture, sound, storage). 'original' (the game's own bug) earns none.
MEDALS = {'game': '🎮', 'engine': '⚙️'}

GAMEIDS = {
    'rebel1': 'Rebel Assault I', 'rebel2': 'Rebel Assault II', 'dig': 'The Dig', 'ft': 'Full Throttle',
    'sky': 'Beneath a Steel Sky', 'atlantis': 'Fate of Atlantis', 'tentacle': 'Day of the Tentacle',
    'samnmax': 'Sam & Max', 'comi': 'The Curse of Monkey Island', 'monkey': 'The Secret of Monkey Island',
    'monkey2': "Monkey Island 2", 'myst': 'Myst', 'mystme': 'Myst ME', 'queen': 'Flight of the Amazon Queen',
}
FOLDERS = {
    'ra1': 'Rebel Assault I', 'rebel1': 'Rebel Assault I', 'ra2': 'Rebel Assault II', 'rebel2': 'Rebel Assault II',
    'foa': 'Fate of Atlantis', 'the dig demo': 'The Dig (demo)', 'digdemo': 'The Dig (demo)',
    'full throttle demo': 'Full Throttle (demo)', 'ftdemo': 'Full Throttle (demo)',
    'bass-cd-1.2': 'Beneath a Steel Sky', 'bass': 'Beneath a Steel Sky', 'dott': 'Day of the Tentacle',
}
UNRECORDED = 'game not recorded'

RUN_START = re.compile(r'^=== .*frame-timing log \(new run\) ===$')
PROF_RE = re.compile(r'^PROF (\d+)ms: shown=(\d+) .*?decoded=(\d+) .*?\((\d+) KB in (\d+) reads')
FILES_RE = re.compile(r'files (\d+) \(max')
INPUT_RE = re.compile(r'\| input (\d+)')
IDLE_RE = re.compile(r' idle (\d+)%')
TEMP_RE = re.compile(r'\| temp (-?\d+(?:\.\d)?)C')
TEMP_EV_RE = re.compile(r'^temperature: (-?\d+(?:\.\d)?) C at start-up')
EV_RE = re.compile(r'^EV (\d+) (.*)$')
OPEN_RE = re.compile(r'^open (?:mass\d?|mmce\d|pfs\d|host):/?(.+?) \(\d+ bytes')
GAME_RE = re.compile(r'^game: target (.*?), gameid (.*?), "(.*?)", .*?extra "(.*?)", path')


def load():
    if os.path.exists(DATA):
        with open(DATA) as f:
            return json.load(f)
    return {'runs': [], 'bugs': []}


def save(db):
    with open(DATA, 'w') as f:
        json.dump(db, f, indent=1, ensure_ascii=False)
        f.write('\n')


def split_runs(text):
    runs, cur = [], None
    for line in text.splitlines():
        if RUN_START.match(line):
            cur = [line]
            runs.append(cur)
        elif cur is not None:
            cur.append(line)
        elif line.strip():
            cur = ['(no header)', line]
            runs.append(cur)
    return runs


def game_title(target, gameid, desc, extra):
    # Short names for known games, so a game keeps one name in every log;
    # other games use ScummVM's description without the "(platform/language)".
    if gameid in GAMEIDS:
        title = GAMEIDS[gameid]
    elif desc and desc != gameid:
        title = re.sub(r'\s*\([^()]*\)$', '', desc) or desc
    else:
        title = gameid or target
    if 'demo' in (target + ' ' + extra + ' ' + desc).lower() and not title.endswith('(demo)'):
        title += ' (demo)'
    return title


def folder_title(path):
    parts = [p for p in path.split('/') if p]
    if len(parts) < 2:
        return None  # a file in the device root (ScummVM.ini and the like)
    return FOLDERS.get(parts[0].lower(), parts[0])


def summarise_temps(points):
    """[(degrees C, CPU busy % or None)] in time order -> summary."""
    cpu = [c for t, c in points if c is not None]
    return {'start': points[0][0], 'end': points[-1][0], 'peak': max(t for t, c in points),
            'cpu': int(round(sum(cpu) / float(len(cpu)))) if cpu else None}


def analyse(lines):
    """Game time per game (ms), tester, date, console, device, build, estimated."""
    info = {'tester': None, 'date': None, 'console': None, 'device': None, 'build': None}
    t = 0
    intervals = []          # (start, end, active, legacy_in_game)
    events = []             # (time, text)
    has_input = False
    for line in lines:
        m = PROF_RE.match(line)
        if m:
            wall, shown, decoded, kb, reads = (int(x) for x in m.groups())
            fm = FILES_RE.search(line)
            files = int(fm.group(1)) if fm else 0
            im = INPUT_RE.search(line)
            if im:
                has_input = True
            busy = kb > 0 or decoded > 0 or shown > 0
            tm = TEMP_RE.search(line)
            idm = IDLE_RE.search(line)
            intervals.append({'start': t, 'end': t + wall, 'input': int(im.group(1)) if im else 0,
                              'busy': busy, 'files': files,
                              'temp': float(tm.group(1)) if tm else None,
                              'cpu': 100 - int(idm.group(1)) if idm else None})
            t += wall
            continue
        m = EV_RE.match(line)
        if m:
            ms, text = int(m.group(1)), m.group(2)
            events.append((ms, text))
            if text == 'log: the tester agreed' and not intervals:
                t = ms  # nothing is measured before the start-up notice is answered
            elif text.startswith('tester: '):
                v = text[8:].strip()
                info['tester'] = None if v == '(not set)' else v
            elif TEMP_EV_RE.match(text):
                info['temp_start'] = float(TEMP_EV_RE.match(text).group(1))
            elif text.startswith('date: '):
                info['date'] = text[6:16]
            elif text.startswith('console: model ') and not info['console']:
                model = text[len('console: model '):].split(',')[0]
                # Early r5 builds logged junk or "unreadable (...)" for the model
                info['console'] = model if re.match(r'^(SCPH|DTL|DESR|PX|SCPN)-?\w+$', model) else None
            elif text.startswith('boot path mmce') and not info['device']:
                info['device'] = 'MMCE'
            elif text.startswith('build: '):
                bm = re.match(r'build: (.*?), (\w+) build', text)
                if bm:
                    info['build'], info['device'] = bm.group(1), bm.group(2).upper()
    run_end = max([t] + [e[0] for e in events])

    # Game spans: (start, end, title)
    spans = []
    game_events = [(ms, GAME_RE.match(tx)) for ms, tx in events if tx.startswith('game: ')]
    estimated = not game_events
    if game_events:
        cur = None
        for ms, text in events:
            gm = GAME_RE.match(text) if text.startswith('game: ') else None
            if gm:
                if cur:
                    spans.append((cur[0], ms, cur[1]))
                cur = (ms, game_title(*gm.groups()))
            elif text == 'game ended' and cur:
                spans.append((cur[0], ms, cur[1]))
                cur = None
        if cur:
            spans.append((cur[0], run_end, cur[1]))
    else:
        # Before r5: a game is running while files are open, read or played;
        # the game is the folder of the last game file opened.
        opens = []
        for ms, text in events:
            om = OPEN_RE.match(text)
            if om:
                title = folder_title(om.group(1))
                if title:
                    opens.append((ms, title))
        for iv in intervals:
            if iv['busy'] or iv['files'] > 0:
                title = UNRECORDED
                for ms, ti in opens:
                    if ms <= iv['end']:
                        title = ti
                spans.append((iv['start'], iv['end'], title))

    # Activity: presses (r5 on) or game activity (before), plus pad events
    activity = [ms for ms, tx in events if tx.startswith('pad:')]
    if has_input:
        activity += [iv['end'] for iv in intervals if iv['input'] > 0]
        activity += [s for s, e, ti in spans]          # starting a game counts
    else:
        activity += [iv['end'] for iv in intervals if iv['busy']]
        activity += [ms for ms, tx in events if OPEN_RE.match(tx)]
    activity.sort()

    def counted(mid):
        i = bisect.bisect_right(activity, mid)
        p = activity[i - 1] if i > 0 else 0
        j = bisect.bisect_left(activity, mid)
        n = activity[j] if j < len(activity) else run_end
        return n - p <= IDLE_LIMIT_MS

    games = {}
    for iv in intervals:
        mid = (iv['start'] + iv['end']) / 2
        title = None
        for s, e, ti in spans:
            if s <= mid < e:
                title = ti
        if title and counted(mid):
            games[title] = games.get(title, 0) + (iv['end'] - iv['start'])
    info['games'] = {k: round(v / 60000.0, 1) for k, v in games.items() if round(v / 60000.0, 1) > 0}

    # Temperature, summarised: the peak of the run, and per game the first and
    # last reading, the peak and the average CPU load. No samples are kept.
    temps, peak = {}, None
    for iv in intervals:
        if iv['temp'] is None:
            continue
        title = ''
        for s0, e0, ti in spans:
            if s0 <= iv['end'] <= e0:
                title = ti
        if peak is None or iv['temp'] > peak[0]:
            peak = [iv['temp'], title, round(iv['end'] / 60000.0, 1)]
        if title:
            temps.setdefault(title, []).append((iv['temp'], iv['cpu']))
    if peak:
        info['temp_peak'] = peak
        info['temps'] = {k: summarise_temps(v) for k, v in temps.items()}
    info['estimated'] = estimated
    return info


def device_from_name(path):
    m = re.search(r'(usb|mx4sio|mmce|ilink|ata)', os.path.basename(path).lower())
    return m.group(1).upper() if m else None


def cmd_add_prof(db, args):
    for path in args.files:
        with open(path, errors='replace') as f:
            runs = split_runs(f.read())
        added = replaced = same = 0
        infos = [analyse(lines) for lines in runs]
        # Runs from before the tester= setting take the name used in the
        # file's other runs.
        named = [i['tester'] for i in infos if i['tester']]
        for lines, info in zip(runs, infos):
            text = '\n'.join(lines)
            key = hashlib.sha1(text.encode()).hexdigest()
            tester = ANON if args.anonymous else (args.tester or info['tester'] or (named[-1] if named else None))
            if not tester:
                sys.exit('%s: no "tester:" line in the log; give --tester NAME or --anonymous' % path)
            if tester.lower() == 'anonymous':
                tester = ANON
            else:  # one spelling per tester: the first one logged
                tester = next((o['tester'] for o in db['runs'] if o['tester'].lower() == tester.lower()), tester)
            games = info['games']
            if args.games and (not games or list(games) == [UNRECORDED]):
                total = sum(games.values())
                names = [g.strip() for g in args.games.split(';') if g.strip()]
                games = {n: round(total / len(names), 1) for n in names}
            rec = {
                'key': key, 'lines': len(lines), 'prefix': hashlib.sha1('\n'.join(lines[:20]).encode()).hexdigest(),
                'tester': tester, 'source': os.path.basename(path),
                'console': args.console or info['console'] or 'unknown',
                'device': args.device or info['device'] or device_from_name(path) or 'unknown',
                'build': info['build'] or 'before r5', 'estimated': info['estimated'], 'games': games,
            }
            for k in ('temp_start', 'temp_peak', 'temps'):
                if info.get(k) is not None:
                    rec[k] = info[k]
            # Same run seen before? Exact match, or a stored run that is the
            # start of this one (the file was sent while the run went on).
            match = None
            for i, old in enumerate(db['runs']):
                if old['key'] == key:
                    match = (i, 'same')
                    break
                if old['lines'] >= 20 and old['lines'] < len(lines) and old['prefix'] == rec['prefix'] and \
                        hashlib.sha1('\n'.join(lines[:old['lines']]).encode()).hexdigest() == old['key']:
                    match = (i, 'grown')
            if match and match[1] == 'same':
                same += 1
            elif match:
                db['runs'][match[0]] = rec
                replaced += 1
            else:
                db['runs'].append(rec)
                added += 1
        print('%s: %d runs, %d added, %d grown, %d already logged' % (path, len(runs), added, replaced, same))


def next_bug_id(db):
    n = max([int(b['id'][1:]) for b in db['bugs'] + db.get('old_bugs', [])] + [0]) + 1
    return 'B%03d' % n


def cmd_add_bug(db, args):
    bug = {'id': next_bug_id(db), 'date': args.date or datetime.date.today().isoformat(), 'tester': args.tester,
           'title': args.title, 'game': args.game, 'device': args.device, 'kind': args.kind,
           'status': args.status, 'notes': args.notes or ''}
    db['bugs'].append(bug)
    print('added %s' % bug['id'])


def cmd_set_bug(db, args):
    for b in db['bugs']:
        if b['id'] == args.id:
            b['status'] = args.status
            if args.kind:
                b['kind'] = args.kind
            if args.notes is not None:
                b['notes'] = args.notes
            print('updated %s' % b['id'])
            return
    sys.exit('no bug %s' % args.id)


def cmd_reset_bugs(db, args):
    """For a launch: start the public list and the medals from zero. The old
    reports stay in the data file, uncounted; bug numbers carry on."""
    n = len(db['bugs'])
    db.setdefault('old_bugs', []).extend(db['bugs'])
    db['bugs'] = []
    print('%d bug reports set aside; run "render" to update the pages' % n)


def medal(b):
    return b['kind'] in MEDALS and b['status'] == 'fixed'


def totals(db):
    t = {}

    def entry(name):
        return t.setdefault(name, {'minutes': 0, 'runs': 0, 'games': set(), 'dates': [],
                                   'medals': {k: 0 for k in MEDALS}})
    for r in db['runs']:
        mins = sum(r['games'].values())
        if mins <= 0:
            continue
        e = entry(r['tester'])
        e['minutes'] += mins
        e['runs'] += 1
        e['games'].update(g for g in r['games'] if g != UNRECORDED)
    for b in db['bugs']:
        if medal(b) and b['tester'] != ANON:
            e = entry(b['tester'])
            e['medals'][b['kind']] += 1
            e['dates'].append(b['date'])
    return t


def date_range(dates):
    """['2026-12-22', '2026-12-23'] -> 'Dec 22–23, 2026'"""
    if not dates:
        return '—'
    a, b = (datetime.date.fromisoformat(d) for d in (min(dates), max(dates)))
    day = lambda d: '%s %d' % (d.strftime('%b'), d.day)
    if a == b:
        return '%s, %d' % (day(a), a.year)
    if a.year != b.year:
        return '%s, %d – %s, %d' % (day(a), a.year, day(b), b.year)
    return '%s–%s, %d' % (day(a), b.day if a.month == b.month else day(b), a.year)


def hm(minutes):
    m = int(round(minutes))
    return '%d h %02d min' % (m // 60, m % 60)


GENERATED = '<!-- Generated by dists/ps2/test-log.py from dists/ps2/test-log.json: do not edit by hand. -->'


def render_scoreboard(db):
    t = totals(db)
    named = sorted((k for k in t if k != ANON),
                   key=lambda k: (-sum(t[k]['medals'].values()), -t[k]['minutes'], k.lower()))
    rows = named + ([ANON] if ANON in t else [])
    out = [GENERATED, '']
    out.append('| Tester | 🎮 Game fixes | ⚙️ Engine fixes | Bugs reported | Game time | Games tested |')
    out.append('|---|---|---|---|---|---|')
    for k in rows:
        e = t[k]
        count = [str(e['medals'][m]) if e['medals'][m] else '—' for m in ('game', 'engine')]
        out.append('| **%s** | %s | %s | %s | %s | %s |' % (
            k, count[0], count[1], date_range(e['dates']), hm(e['minutes']), ', '.join(sorted(e['games'])) or '—'))
    if not rows:
        out.append('| — | — | — | — | 0 h 00 min | — |')
    return '\n'.join(out)


def render_open_spots():
    """Phase 1 engines without a result yet, read from the table in TESTING.md."""
    with open(TESTING) as f:
        s = f.read()
    i = s.find('## Phase 1')
    s = s[i:s.find('\n### ', i)]
    free, demo, other = [], [], []
    for line in s.splitlines():
        c = [x.strip() for x in line.strip().strip('|').split('|')]
        if len(c) != 6 or c[4] != '—':
            continue
        name = '%s (%s)' % (c[0].replace('*', ''), re.sub(r' \([^()]*\)', '', c[1]))
        (free if 'freeware' in c[2] or 'fan games' in c[2] else demo if c[2] != '—' else other).append(name)
    out = [GENERATED, '']
    for title, names in (('Free full games', free), ('Free demos', demo), ('Needs your own copy', other)):
        if names:
            out.append('* **%s:** %s' % (title, '; '.join(names)))
    return '\n'.join(out)


def render_details(db):
    out = [GENERATED, '', '### Bug reports', '']
    out.append('| Tester | Reported | Fixed | Open | Dates | Found in |')
    out.append('|---|---|---|---|---|---|')
    by = {}
    for b in db['bugs']:
        by.setdefault(b['tester'], []).append(b)
    for k, bugs in sorted(by.items(), key=lambda kv: (-len(kv[1]), kv[0].lower())):
        fixed = sum(1 for b in bugs if b['status'] == 'fixed')
        still = sum(1 for b in bugs if b['status'] in ('open', 'confirmed'))
        where = {}
        for b in bugs:
            where[b['game']] = where.get(b['game'], 0) + 1
        out.append('| %s | %d | %d | %d | %s | %s |' % (
            k, len(bugs), fixed, still, date_range([b['date'] for b in bugs]),
            ', '.join('%s: %d' % kv for kv in sorted(where.items(), key=lambda kv: (-kv[1], kv[0])))))
    if not by:
        out.append('| — | 0 | 0 | 0 | — | none reported yet |')
    out += ['', '### Console temperatures', '']
    out.append('From the MechaCon\'s temperature sensor, on consoles that have one (r5 on). It is the '
               'sensor the drive controller reads (where it sits varies by model), not one on the CPU or '
               'graphics chip, so it shows how warm the console gets inside rather than chip temperatures.')
    out.append('')
    warn = db.get('settings', {}).get('temp_warn_c')
    trows = temp_rows(db)
    out.append('| Tester | Console | Runs | At start-up | Peak | Peak during | |')
    out.append('|---|---|---|---|---|---|---|')
    for (tester, console), e in trows:
        starts = e['starts']
        st = ('%.1f–%.1f °C' % (min(starts), max(starts)) if len(set(starts)) > 1 else '%.1f °C' % starts[0]) \
            if starts else '—'
        pk, game, minute = e['peak']
        flag = '⚠️ at or above %g °C' % warn if warn is not None and pk >= warn else ''
        out.append('| %s | %s | %d | %s | %.1f °C | %s, %d min into the run | %s |' % (
            tester, console, e['runs'], st, pk, game or 'launcher', minute, flag))
    if not trows:
        out.append('| — | — | 0 | — | — | no readings yet | |')
    est = sum(1 for r in db['runs'] if r['estimated'] and sum(r['games'].values()) > 0)
    if est:
        out.append('')
        out.append('**Game time:** %d of %d runs come from logs made before r5, which had no game start/end or '
                   'button-press markers; their game time is estimated from game activity.' % (
                       est, sum(e['runs'] for e in totals(db).values())))
    return '\n'.join(out)


def temp_rows(db):
    """Per tester and console: runs with readings, start-up temps, peak."""
    rows = {}
    for r in db['runs']:
        if 'temp_peak' not in r:
            continue
        e = rows.setdefault((r['tester'], r['console']), {'runs': 0, 'starts': [], 'peak': None})
        e['runs'] += 1
        if r.get('temp_start') is not None:
            e['starts'].append(r['temp_start'])
        if e['peak'] is None or r['temp_peak'][0] > e['peak'][0]:
            e['peak'] = r['temp_peak']
    return sorted(rows.items(), key=lambda kv: (-kv[1]['peak'][0], kv[0][0].lower()))


def cmd_temps(db, args):
    """Temperature summaries as CSV, one row per run and game."""
    w = csv.writer(open(args.csv, 'w', newline='') if args.csv else sys.stdout)
    w.writerow(['tester', 'console', 'device', 'source', 'game', 'minutes', 'start_c', 'end_c', 'peak_c', 'cpu_busy_pct'])
    n = 0
    for r in db['runs']:
        if args.tester and r['tester'].lower() != args.tester.lower():
            continue
        if args.console and r['console'] != args.console:
            continue
        for game, e in r.get('temps', {}).items():
            w.writerow([r['tester'], r['console'], r['device'], r['source'], game, r['games'].get(game, 0),
                        e['start'], e['end'], e['peak'], '' if e['cpu'] is None else e['cpu']])
            n += 1
    if args.csv:
        print('%s: %d rows' % (args.csv, n))


def cmd_set_temp_warn(db, args):
    db.setdefault('settings', {})['temp_warn_c'] = None if args.off else args.celsius
    print('temperature warning:', 'off' if args.off else '%g C' % args.celsius)


def render_readme(db):
    t = totals(db)
    named = sorted((k for k in t if k != ANON), key=lambda k: (-t[k]['minutes'], k.lower()))
    names = ', '.join(named) if named else 'none yet'
    return ('* **Testers** (Discord names, most game time first; see [TESTING.md](TESTING.md#scoreboard)): %s. '
            'Thank you for the hours on real hardware.' % names)


def replace_between(path, begin, end, body):
    with open(path) as f:
        s = f.read()
    i, j = s.find(begin), s.find(end)
    if i < 0 or j < 0:
        sys.exit('%s: markers %s / %s not found' % (path, begin, end))
    s = s[:i + len(begin)] + '\n' + body + '\n' + s[j:]
    with open(path, 'w') as f:
        f.write(s)


def cmd_render(db, args):
    for name, body in (('scoreboard', render_scoreboard(db)), ('open-spots', render_open_spots()),
                       ('details', render_details(db))):
        replace_between(TESTING, '<!-- %s:begin -->' % name, '<!-- %s:end -->' % name, body)
    replace_between(README, '<!-- testers:begin -->', '<!-- testers:end -->', render_readme(db))
    print('updated TESTING.md and README.md')


def cmd_show(db, args):
    for r in db['runs']:
        print('%-10s %-8s %-12s %s %s%s%s' % (r['tester'], r['device'], r['console'], r['source'],
                                              ', '.join('%s %.1f min' % kv for kv in r['games'].items()) or '-',
                                              ' (estimated)' if r['estimated'] else '',
                                              ' | temp start %s, peak %.1f C' % (r.get('temp_start'), r['temp_peak'][0])
                                              if 'temp_peak' in r else ''))
    for k, e in sorted(totals(db).items(), key=lambda kv: -kv[1]['minutes']):
        print('%-12s %s, %d runs, %d game and %d engine medals' % (k, hm(e['minutes']), e['runs'], e['medals']['game'],
                                                                         e['medals']['engine']))


def main():
    ap = argparse.ArgumentParser(description='ScummVMM tester log')
    ap.add_argument('--db', help='data file (default dists/ps2/test-log.json)')
    sub = ap.add_subparsers(dest='cmd', required=True)
    p = sub.add_parser('add-prof')
    p.add_argument('files', nargs='+')
    g = p.add_mutually_exclusive_group()
    g.add_argument('--tester')
    g.add_argument('--anonymous', action='store_true')
    p.add_argument('--console')
    p.add_argument('--device')
    p.add_argument('--games', help='games for logs that name none, separated by ";"')
    p = sub.add_parser('add-bug')
    p.add_argument('--tester', required=True)
    p.add_argument('--title', required=True)
    p.add_argument('--game', required=True)
    p.add_argument('--device', required=True)
    p.add_argument('--kind', required=True, choices=['game', 'engine', 'original'])
    p.add_argument('--status', default='open', choices=['open', 'confirmed', 'fixed', 'wontfix', 'duplicate', 'not a bug'])
    p.add_argument('--date')
    p.add_argument('--notes')
    p = sub.add_parser('set-bug')
    p.add_argument('id')
    p.add_argument('--status', required=True, choices=['open', 'confirmed', 'fixed', 'wontfix', 'duplicate', 'not a bug'])
    p.add_argument('--kind', choices=['game', 'engine', 'original'])
    p.add_argument('--notes')
    sub.add_parser('reset-bugs', help='for a launch: empty the bug list and medals, setting old reports aside')
    sub.add_parser('render')
    sub.add_parser('show')
    p = sub.add_parser('temps', help='temperature summaries as CSV')
    p.add_argument('--tester')
    p.add_argument('--console')
    p.add_argument('--csv', help='write to this file instead of the screen')
    p = sub.add_parser('set-temp-warn', help='flag peaks at or above this temperature in TESTING.md')
    g = p.add_mutually_exclusive_group(required=True)
    g.add_argument('celsius', nargs='?', type=float)
    g.add_argument('--off', action='store_true')
    args = ap.parse_args()
    global DATA
    if args.db:
        DATA = args.db
    db = load()
    {'add-prof': cmd_add_prof, 'add-bug': cmd_add_bug, 'set-bug': cmd_set_bug, 'reset-bugs': cmd_reset_bugs,
     'render': cmd_render, 'show': cmd_show, 'temps': cmd_temps,
     'set-temp-warn': cmd_set_temp_warn}[args.cmd](db, args)
    if args.cmd in ('add-prof', 'add-bug', 'set-bug', 'reset-bugs', 'set-temp-warn'):
        save(db)


if __name__ == '__main__':
    main()
