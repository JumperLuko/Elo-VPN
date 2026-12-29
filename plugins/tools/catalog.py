#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The catalog of the plugins.

  catalog.py pack OUT ID FILE   package one local build for developer mode
  catalog.py check [ID...]      is every plugin.json as it should be?
  catalog.py names ID           each platform and the name of its program
  catalog.py make OUT [ID...]   catalog.json and SHA256SUMS in OUT, for what was compiled there

plugins/catalog.txt has the number of the catalog, which grows with each one,
and the plugins that were taken back.
"""
import hashlib, json, os, re, sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLATFORMS = ('linux-x86_64', 'windows-x86_64', 'windows-i686')
USES = ('voice', 'friends', 'network', 'ports')
TYPES = ('switch', 'choice', 'number', 'text')
PAGES = ('all', 'friend', 'net')
API = {'voice': (1,), 'friends': (2, 3)}  # what each kind needs; an older Elo says that a newer one is needed


class Wrong(Exception):
    pass


def need(ok, what):
    if not ok:
        raise Wrong(what)


def said(x, most, where):
    """A text in English and Portuguese."""
    need(isinstance(x, dict) and set(x) == {'en', 'pt'}, f'{where}: "en" and "pt" are needed, and nothing else')
    for k, v in x.items():
        need(isinstance(v, str) and 0 < len(v) <= most and v.isprintable(), f'{where}, {k}: one line, at most {most} characters')


def setting(s):
    need(isinstance(s, dict), 'settings: not an object')
    k = s.get('key')
    need(isinstance(k, str) and re.fullmatch(r'[a-z][a-z0-9-]{0,31}', k), 'settings: "key" has small letters, digits and -')
    t, d, extra = s.get('type'), s.get('default'), set()
    need(t in TYPES, f'{k}: "type" is one of {", ".join(TYPES)}')
    if t == 'switch':
        need(isinstance(d, bool), f'{k}: "default" is true or false')
    elif t == 'choice':
        extra, v = {'values'}, s.get('values')
        need(isinstance(v, list) and 2 <= len(v) <= 8, f'{k}: 2 to 8 "values"')
        for x in v:
            need(isinstance(x, dict) and set(x) == {'value', 'en', 'pt'}, f'{k}: each value has "value", "en" and "pt"')
            need(re.fullmatch(r'[a-z0-9-]{1,32}', str(x['value'])), f'{k}: "value" has small letters, digits and -')
            said({a: x[a] for a in ('en', 'pt')}, 24, k)
        need(d in [x['value'] for x in v], f'{k}: "default" is one of the values')
    elif t == 'number':
        extra = {'min', 'max'}
        need(all(type(s.get(a)) is int for a in ('min', 'max', 'default')) and s['min'] <= d <= s['max'], f'{k}: "min", "max" and "default" are whole numbers')
    else:
        extra = {'secret'}
        need(isinstance(d, str) and len(d) <= 300 and s.get('secret') in (None, True, False), f'{k}: "default" is a text')
    left = set(s) - {'key', 'type', 'name', 'about', 'default'} - extra
    need(not left, f'{k}: unknown: {", ".join(sorted(left))}')
    said(s.get('name'), 40, f'{k}, name')
    if 'about' in s:
        said(s['about'], 160, f'{k}, about')


def read(i):
    try:
        with open(f'{HERE}/{i}/plugin.json', encoding='utf-8') as f:
            p = json.load(f)
        need(isinstance(p, dict), 'not an object')
        fields = {'id', 'version', 'api', 'name', 'about', 'author', 'license', 'uses', 'settings', 'platforms'}
        need(set(p) - {'pages'} == fields, 'missing or unknown: ' + ', '.join(sorted(set(p) - {'pages'} ^ fields)))
        need(p['id'] == i and re.fullmatch(r'[a-z][a-z0-9-]{1,31}', i) and not i.startswith('elo-vpn'), '"id" is the name of the folder: small letters, digits and -')
        need(re.fullmatch(r'\d{1,4}\.\d{1,4}\.\d{1,4}', str(p['version'])), '"version" is like 1.0.0')
        said(p['name'], 32, 'name'), said(p['about'], 200, 'about')
        for k in ('author', 'license'):
            need(isinstance(p[k], str) and 0 < len(p[k]) <= 80 and p[k].isprintable(), k)
        need(isinstance(p['uses'], list) and len(set(p['uses'])) == len(p['uses']) and set(p['uses']) <= set(USES), f'"uses" has only {", ".join(USES)}')
        main = [u for u in p['uses'] if u in API]
        need(len(main) == 1, '"uses" has "voice" or "friends", and not both')
        need(p['api'] in API[main[0]], f'"api" is {" or ".join(map(str, API[main[0]]))} for {main[0]}')
        need(p['api'] >= 3 or not ('pages' in p or 'ports' in p['uses']), '"pages" and "ports" need "api" 3')
        need(isinstance(p.get('pages', {}), dict) and set(p.get('pages', {})) <= set(PAGES), f'"pages" has only {", ".join(PAGES)}')
        for k, x in p.get('pages', {}).items():
            said(x, 40, f'pages, {k}')
        need(isinstance(p['settings'], list) and len(p['settings']) <= 12, 'at most 12 settings')
        for s in p['settings']:
            setting(s)
        need(len({s['key'] for s in p['settings']}) == len(p['settings']), 'two settings with one key')
        need(p['platforms'] and set(p['platforms']) <= set(PLATFORMS), f'"platforms" has only {", ".join(PLATFORMS)}')
        for f in ('build.sh', 'README.md', 'LICENSES'):
            need(os.path.isfile(f'{HERE}/{i}/{f}'), f + ' is missing')
        return p
    except (OSError, ValueError, TypeError, Wrong) as e:
        raise Wrong(f'{i}: {e}') from None


def name_of(p, platform):
    return f"{p['id']}-{p['version']}-{platform}" + ('.exe' if platform.startswith('windows') else '')


def everybody():
    return sorted(d for d in os.listdir(HERE) if os.path.isfile(f'{HERE}/{d}/plugin.json'))


def tab(plugins):
    """Build the signed page in display order. A final * collects ungrouped entries."""
    with open(f'{HERE}/tab.json', encoding='utf-8') as f:
        layout = json.load(f)
    need(isinstance(layout, list) and len(layout) <= 32, 'tab.json: expected up to 32 sections')
    remaining = {p['id']: p for p in plugins}
    sections = []
    for group in layout:
        need(isinstance(group, dict) and set(group) == {'title', 'plugins'}, 'tab.json: each section needs title and plugins')
        said(group['title'], 48, 'tab.json: title')
        ids = group['plugins']
        need(isinstance(ids, list) and all(isinstance(i, str) for i in ids), 'tab.json: expected a list of IDs')
        if ids == ['*']:
            ids = list(remaining)
        items = [remaining.pop(i) for i in ids if i in remaining]
        if items:
            sections.append({'title': group['title'], 'plugins': items})
    need(not remaining, 'tab.json: missing ' + ', '.join(remaining))
    return sections


def make(out, ids):
    number, gone = 0, []
    with open(f'{HERE}/catalog.txt', encoding='utf-8') as f:
        for line in f:
            w = line.split('#')[0].split()
            if w[:1] == ['number'] and len(w) == 2:
                number = int(w[1])
            elif w[:1] == ['taken-back'] and len(w) == 2:
                gone.append(w[1])
            else:
                need(not w, 'catalog.txt: ' + line.strip())
    need(number > 0, 'catalog.txt has no number')
    sums, all_, terms = {}, [], ''
    for p in map(read, ids):
        need(p['id'] not in gone, p['id'] + ' was taken back')
        with open(f"{HERE}/{p['id']}/LICENSES", encoding='utf-8') as f:
            terms += f"======== {p['id']}\n\n{f.read().strip()}\n\n"
        files = {}
        for platform in p.pop('platforms'):
            n = name_of(p, platform)
            if not os.path.isfile(f'{out}/{n}'):
                continue
            with open(f'{out}/{n}', 'rb') as f:
                b = f.read()
            need(0 < len(b) <= 50_000_000, n + ' is empty or larger than 50 MB')
            sums[n] = hashlib.sha256(b).hexdigest()
            files[platform] = {'name': n, 'size': len(b), 'sha256': sums[n]}
        need(files, p['id'] + ' was not compiled')
        all_.append({**p, 'files': files})
    text = json.dumps({'catalog': 1, 'number': number, 'tab': tab(all_), 'taken_back': sorted(gone)}, ensure_ascii=False, indent=1) + '\n'
    need(len(text.encode()) <= 2_000_000, 'catalog.json exceeds the client limit')
    programs = len(sums)
    for n, t in (('catalog.json', text), ('licenses.txt', terms)):
        with open(f'{out}/{n}', 'w', encoding='utf-8') as f:
            f.write(t)
        sums[n] = hashlib.sha256(t.encode()).hexdigest()
    extra = set(os.listdir(out)) - set(sums) - {'SHA256SUMS', 'SHA256SUMS.sig'}
    need(not extra, 'not of any plugin: ' + ', '.join(sorted(extra)))
    with open(f'{out}/SHA256SUMS', 'w', encoding='utf-8') as f:
        f.writelines(f'{h}  {n}\n' for n, h in sorted(sums.items()))
    need(os.path.getsize(f'{out}/SHA256SUMS') < 65536, 'SHA256SUMS exceeds the verifier limit')
    print(f'catalog {number}, plugins: {len(all_)}, programs: {programs}')


def pack(out, i, to):
    """A line that says what it is, the plugin.json in one line, and the programs."""
    p, files, body = read(i), {}, b''
    for platform in p.pop('platforms'):
        n = f'{out}/{name_of(p, platform)}'
        if os.path.isfile(n):
            with open(n, 'rb') as f:
                b = f.read()
            need(0 < len(b) <= 50_000_000, n + ' is empty or larger than 50 MB')
            files[platform] = {'at': len(body), 'size': len(b), 'sha256': hashlib.sha256(b).hexdigest()}
            body += b
    need(files, i + ' was not compiled')
    need(to.endswith('.eloplugin'), 'the file must end in .eloplugin')
    with open(to, 'wb') as f:
        f.write(b'EloPlugin 1\n' + json.dumps({**p, 'files': files}, ensure_ascii=False).encode() + b'\n' + body)
    print(f"{to}: {i} {p['version']}, {', '.join(files)}")


def main(a):
    if a[:1] == ['check']:
        plugins = list(map(read, a[1:] or everybody()))
        tab(plugins)
        for p in plugins:
            print(f"{p['id']} {p['version']}: fine")
    elif a[:1] == ['names'] and len(a) == 2:
        p = read(a[1])
        for x in p['platforms']:
            print(x, name_of(p, x))
    elif a[:1] == ['pack'] and len(a) == 4:
        pack(*a[1:])
    elif a[:1] == ['make'] and len(a) > 1:
        make(a[1], a[2:] or everybody())
    else:
        sys.exit(__doc__)


try:
    main(sys.argv[1:])
except (OSError, ValueError, Wrong) as e:
    sys.exit(f'catalog: {e}')
