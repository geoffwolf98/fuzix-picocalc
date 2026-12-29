#!/usr/bin/env python3
"""Every command and game that goes into the image is in PROGRAMS.md, and nothing else"""
import os, re, sys
P = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
have, cwd = set(), ''
for l in open(P + '/update-flash.sh'):
    w = l.lstrip('#').split()
    if len(w) == 2 and w[0] == 'cd': cwd = w[1]
    if cwd not in ('/bin', '/usr/games'): continue
    if len(w) in (2, 3) and w[0] == 'bget': have.add(os.path.basename(w[-1]))
    if len(w) == 3 and w[0] == 'ln': have.add(w[2])
text = open(P + '/../../../PROGRAMS.md').read()
told = {n for l in text.split('\n') if l.startswith('| `') for n in re.findall('`([^`]+)`', l.split('|')[1])}
series = {n for n in have if re.match(r'(adv|myst)\d', n)}
files = {n for n in have if '.' in n}        # what the games read
bad = ['%s is not in PROGRAMS.md' % n for n in sorted(have - told - series - files)]
bad += ['%s is in PROGRAMS.md but not in the image' % n for n in sorted(told - have)]
print('\n'.join(bad)); print('%d programs, %d faults' % (len(have), len(bad)))
sys.exit(bool(bad) or len(have) < 200)
