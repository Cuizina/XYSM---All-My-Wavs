# The main thread's part of a macOS `sample` file: calls that took over 1.5% of the time.
import re, sys
for name in sys.argv[1:]:
    text = open(name, errors='replace').read(); print('=====', name)
    part = text.split('Call graph:')[1].split('Total number in stack')[0]; keep = False; total = 0; last = None; seen = 0
    for line in part.splitlines():
        m = re.match(r'^([ +!:|]*)(\d+) (.*)$', line)
        if not m: continue
        depth, n, what = len(m[1]), int(m[2]), m[3]
        if 'Thread_' in what: seen += 1; keep = seen == 1; total = n
        if not keep or n < total * 0.015: continue
        what = re.sub(r'\s*\[0x.*', '', what); what = re.sub(r'\+ [\d,.]+', '', what); what = re.sub(r'\(in ([^)]*)\)', r'{\1}', what)
        if re.search(r'__CFRunLoop|CFRunLoop|NSApp|HIToolbox|dispatch_', what) and n == last: continue
        last = n; print(f'{depth:3d} {n:5d} {what[:130]}')
    tail = text.split('Sort by top of stack')
    if len(tail) > 1: print('\n'.join(l[:120] for l in tail[1].splitlines()[1:28]))
