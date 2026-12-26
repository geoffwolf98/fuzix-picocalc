import sys, math, json, re, time, os, random
print("hello", sys.version, sys.platform, sys.argv, sys.maxsize)
print(2**200, 1/3, math.sqrt(2), 1e300*10, round(2.675,2), "%.3f" % math.pi)
print([x*x for x in range(10) if x%2], {"a":1,"b":[1,2]}, {1,2,3})
class A:
    def __init__(s,n): s.n=n
    def __repr__(s): return f"<A {s.n:>5}>"
print(sorted([A(3),A(1)],key=lambda a:a.n))
print(json.dumps({"x":[1,2.5,None,True]}), json.loads('{"q":"\\u00e9"}'))
m=re.match(r"(\w+)=(\d+)","abc=123"); print(m.group(1),m.group(2))
def g():
    for i in range(3): yield i
print(list(g()), sum(g()))
try: 1/0
except ZeroDivisionError as e: print("caught",e)
with open("pt.txt","w") as f: f.write("line1\nline2\n")
print([l.strip() for l in open("pt.txt")]); 
def deep(n): return 0 if n==0 else 1+deep(n-1)
print(deep(40))
try: deep(5000)
except RuntimeError as e: print("RuntimeError",e)
l=[]
try:
    while 1: l.append(bytearray(1000))
except MemoryError as e: n=len(l); l=None; print("MemoryError", n > 90)
print(time.localtime(0), random.randint(1,1), math.factorial(20))
print(1e300, math.nan, math.isnan(math.nan), 1.7976931348623157e308, 1418774543.0 // 1)
import lib.part, shape
print(lib.part.name, shape.area(3), sys.path[1])
a = time.ticks_ms(); time.sleep(0.25); b = time.ticks_diff(time.ticks_ms(), a); print(250 <= b < 1000)
a = time.time_ns(); time.sleep_ms(120); print(time.time_ns() - a >= 119000000)
with open("pt.txt", "a") as f: f.write("3")
print(open("pt.txt").read()[-3:].encode(), os.stat("pt.txt")[6], os.getenv("NONE"), os.getenv("NONE", 5))
try: open("none.txt")
except OSError as e: print(e, e.errno)
os.remove("pt.txt")
try: exec("a b")
except SyntaxError as e: print("SyntaxError", e)
raise ValueError("end")
