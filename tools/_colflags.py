import struct
p = r"C:\Users\Chipachipy\Desktop\有问题.nif"
d = open(p, "rb").read()
# bhkCollisionObject: target=2, flags=1, body=8 (来自 pyNifly 读取)
for pat, tag in (
    (struct.pack("<III", 2, 1, 8), "target,flags,body"),
    (struct.pack("<II", 2, 1), "target,flags"),
):
    idx = d.find(pat)
    hits = []
    while idx >= 0:
        hits.append(idx)
        idx = d.find(pat, idx + 1)
    print(tag, "hits:", [hex(h) for h in hits])
    for h in hits[:3]:
        s = max(0, h-8); e = min(len(d), h+20)
        print("   ctx:", d[s:e].hex(" "))
