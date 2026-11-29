"""STL の外形寸法を出す。"""
import sys
from check_clash import load
import numpy as np
for p in sys.argv[1:3]:
    t = load(p).reshape(-1, 3)
    d = t.max(0) - t.min(0)
    print(f"{sys.argv[3]} {p.split('/')[-1]}: {d[0]:.1f} x {d[1]:.1f} x {d[2]:.1f} mm")
