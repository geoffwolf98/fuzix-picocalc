#!/usr/bin/env python3
"""Turn the tests of Toybox (tests/*.test, 0BSD) into scripts for the shell of FUZIX.

convert.py TOYBOX/tests OUTDIR name...    only reads them: nothing of it is run here.

Each "testing" or "testcmd" becomes a call of the program testing (testing.c), other
lines stay. What our shell does not know is rewritten, or left out and counted."""
import os, re, sys

def logical(text):
    """The commands of a script: lines, joined where a quote or an operator goes on"""
    out, cur, i, n, q = [], '', 0, len(text), ''
    while i < n:
        c = text[i]
        m = not q and re.compile(r"<<\s*(['\"]?)(\w+)\1").match(text, i)
        if m and '\n' + m[2] + '\n' in text[m.end():]:   # what follows is text, up to that word
            e = text.index('\n', m.end())
            z = text.index('\n' + m[2] + '\n', e) + len(m[2]) + 1
            out.append(cur + text[i:z]); cur = ''; i = z + 1
            continue
        if q == "'":
            cur += c
            if c == "'": q = ''
        elif q == "$'":
            cur += c
            if c == '\\': i += 1; cur += text[i]
            elif c == "'": q = ''
        elif c == '\\':
            if text[i + 1:i + 2] == '\n' and not q: cur += ' '; i += 2; continue
            cur += text[i:i + 2]; i += 1
        elif q == '"':
            cur += c
            if c == '"': q = ''
        elif c in '"\'':
            q = "$'" if c == "'" and cur.endswith('$') else c
            cur += c
        elif c == '#' and (not cur or cur[-1] in ' \t\n;'):
            while i < n and text[i] != '\n': i += 1
            continue
        elif c == '\n':
            if re.search(r'(&&|\|\||\|)\s*$', cur): cur += ' '
            else:
                if cur.strip(): out.append(cur.strip())
                cur = ''
        else: cur += c
        i += 1
    if cur.strip(): out.append(cur.strip())
    return out

def words(s):
    """Raw words, and what follows the first operator outside of quotes"""
    out, cur, q, i = [], '', '', 0
    while i < len(s):
        c = s[i]
        if q:
            cur += c
            if c == '\\' and q != "'": i += 1; cur += s[i:i + 1]
            elif c == q[-1]: q = ''
        elif c in '"\'':
            q = "$'" if c == "'" and cur.endswith('$') else c; cur += c
        elif c == '\\': cur += s[i:i + 2]; i += 1
        elif c in ' \t\n':
            if cur: out.append(cur); cur = ''
        elif c in ';&|<>':
            if cur: out.append(cur)
            return out, s[i:]
        else: cur += c
        i += 1
    if cur: out.append(cur)
    return out, ''

ESC = {'n': '\n', 't': '\t', 'r': '\r', 'a': '\a', 'b': '\b', 'f': '\f', 'v': '\v', 'e': '\033', '\\': '\\', "'": "'", '"': '"'}

def quote(s): return "'" + s.replace("'", "'\\''") + "'"

def dollar_quotes(s):
    def one(m):
        t = re.sub(r"\\(x[0-9a-fA-F]{1,2}|[0-7]{1,3}|.)", lambda k:
            chr(int(k[1][1:], 16)) if k[1][0] == 'x' and len(k[1]) > 1 else
            chr(int(k[1], 8)) if k[1][0] in '01234567' else ESC.get(k[1], '\\' + k[1]), m[1], flags=re.S)
        if any(ord(c) > 126 or c == '\0' for c in t): raise ValueError("$'' with bytes")
        return quote(t)
    return re.sub(r"\$'((?:\\.|[^'\\])*)'", one, s, flags=re.S)

def adapt(s, code=True):
    """Shell text for our shell, or an error that says why not"""
    s = dollar_quotes(s)
    s = re.sub(r'\$\(([^()"\'`]*)\)', r'`\1`', s)
    s = re.sub(r'&>>?\s*(\S+)', r'>\1 2>&1', s)
    s = s.replace('2>/dev/null 2>&1', '2>/dev/null')
    if code: s = re.sub(r'(\[[^\]]*?) == ', r'\1 = ', s)
    for bad, why in ((r'\$\(', '$( )'), (r'\$\{[^}]*[:#%/^,]', '${ }'), (r'\[\[ ', '[['), (r'<\(', '<( )'),
                     (r'<<', '<<'), (r'(^|[;&|(]\s*)!\s', '!'), (r'\$\(\(|^\s*\(\(', '(( ))'),
                     (r'\bfunction\b|\blocal\b|\bshopt\b', 'function'), (r'\w*\{[\w.]*,[\w.,]*\}', '{a,b}'), (r'\{\d+\.\.\d+\}', '{1..9}')):
        if code and re.search(bad, s, re.M): raise ValueError(why)
    return s

def convert(path, name, left):
    text = open(path, encoding='utf-8', errors='surrogateescape').read()
    out, n, block, depth, blanks = [], 0, [], 0, ''
    def one(cmd):
        nonlocal n, blanks
        if re.match(r'(export\s+)?NOSPACE=', cmd) and 'test' not in cmd: blanks = '-w '; return ''
        if re.search(r'<<\s*[\'"\w]', cmd): return cmd
        opt, w = blanks, words(cmd)
        w, rest = w
        if not w: return adapt(cmd)
        if re.search(r'\bSKIP=', cmd): raise ValueError('SKIP')
        if '$FILES' in cmd: raise ValueError('needs files of Toybox')
        while w and re.match(r'\w+=', w[0]) and len(w) > 1 and w[1] in ('testing', 'testcmd', 'toyonly'):
            if w[0].startswith('NOSPACE'): opt = '-w '
            elif w[0].startswith('LC_ALL') or w[0].startswith('LANG'): pass
            else: raise ValueError('EVAL')
            w = w[1:]
        if w[0] == 'toyonly': raise ValueError('only for toybox')
        if w[0] == 'txpect': raise ValueError('txpect')
        if w[0] in ('testing', 'testcmd'):
            if len(w) != 6: raise ValueError('%d words' % len(w))
            a = [adapt(x, i == 1) for i, x in enumerate(w[1:])]
            if '"' in a[0] and '`' in a[0]: a[0] = "''"
            if len(''.join(a)) > 3500: raise ValueError('too long')
            if any(ord(c) > 126 for x in a for c in x): raise ValueError('not ASCII')
            opt += '-c %s ' % name if w[0] == 'testcmd' else ''
            n += 1
            return 'testing %s-- %s %s' % (opt, ' '.join(a), rest)
        if w[0] == 'skipnot': return 'testing -s ' + quote(adapt(cmd[7:].strip()))
        if w[0] == 'optional' or 'testing.sh' in cmd or w[0] == 'utf8locale': return ''
        t = adapt(cmd)
        m = re.match(r'(?:export\s+)?(\w+)=\S*$', t) or re.match(r'''(?:export\s+)?(\w+)=("[^"]*"|'[^']*'|`[^`]*`)$''', t, re.S)
        if m: t = re.sub(r'^export\s+', '', t) + '; export ' + m[1]
        return t
    for cmd in logical(text):
        first = re.match(r'[\w{}()]*', cmd)[0]
        opens = bool(re.match(r'(\w+=\S*;\s*)?(if|for|while|case|until)\b', cmd)) or bool(re.search(r'\(\)\s*(\{|$)', cmd)) or cmd == '{'
        closes = bool(re.search(r'(^|[;\s])(fi|done|esac|\})\s*$', cmd))
        if opens or depth:
            block.append(cmd)
            depth += opens and not closes
            depth -= closes and not opens
            if depth > 0: continue
            b, block, depth = block, [], 0
            try:
                if any('()' in x for x in b): raise ValueError('function')
                if any(re.match(r'exit\b|return\b', x) for x in b): raise ValueError('gives up on some systems')
                r, k = [], n
                for x in b:
                    m = re.match(r'(do|then|else)\s+(.*)$', x, re.S)
                    r.append(x if re.match(r'(if|for|while|case|until|do|then|else|elif|fi|done|esac)\b', x) and not m and 'testing' not in x and not adapt(x) != x else
                             m[1] + ' ' + one(m[2]) if m else one(x))
                out.append('\n'.join(r))
            except ValueError as e:
                n = k if 'k' in locals() else n
                left.append((name, 'block: ' + str(e), b[0][:60]))
            continue
        try:
            t = one(cmd)
            if t: out.append(t)
        except ValueError as e:
            left.append((name, str(e), cmd[:70].replace('\n', ' ')))
    return out, n

src, dst, names = sys.argv[1], sys.argv[2], sys.argv[3:]
left, total = [], 0
for name in names:
    p = os.path.join(src, name + '.test')
    if not os.path.exists(p): print('no tests for', name); continue
    out, n = convert(p, name, left)
    total += n
    with open(os.path.join(dst, name), 'w', encoding='utf-8', errors='surrogateescape') as f:
        f.write('C=%s; export C\n' % name + '\n'.join(out) + '\n')
with open(os.path.join(dst, 'LEFT_OUT'), 'w', errors='surrogateescape') as f:
    for l in left: f.write('%s: %s: %s\n' % l)
print(total, 'tests,', len(left), 'lines left out')
