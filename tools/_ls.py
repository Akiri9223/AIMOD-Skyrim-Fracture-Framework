import os, sys
d = r"C:\Users\Chipachipy\Desktop"
for f in os.listdir(d):
    if f.lower().endswith(".nif"):
        p = os.path.join(d, f)
        print(repr(f), os.path.getsize(p), repr(os.path.getmtime(p)))
print("---- cwd ----", os.getcwd())
