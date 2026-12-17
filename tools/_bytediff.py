import sys
a = open(r"C:\Users\Chipachipy\Desktop\没问题.nif","rb").read()
b = open(r"C:\Users\Chipachipy\Desktop\有问题.nif","rb").read()
print("sizes:", len(a), len(b))
n = min(len(a), len(b))
diffs = [i for i in range(n) if a[i] != b[i]]
print("diff bytes:", len(diffs))
# 聚类成段
runs = []
for i in diffs:
    if runs and i - runs[-1][1] <= 4:
        runs[-1][1] = i
    else:
        runs.append([i, i])
for s, e in runs:
    s0, e0 = max(0, s-8), min(n, e+9)
    print(f"  @0x{s:04X}-0x{e:04X}  good={a[s0:e0].hex(' ')}")
    print(f"                bad ={b[s0:e0].hex(' ')}")
