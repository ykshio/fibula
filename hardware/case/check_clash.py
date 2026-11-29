"""ケースと中の部品（ghost）の重なりの体積を出す。0.5 mm^3 を超えたら失敗。"""
import sys, struct, numpy as np

def load(path):
    try: data = open(path, 'rb').read()
    except FileNotFoundError: return np.zeros((0, 3, 3))
    if data[:5] == b'solid' and b'facet' in data[:300]:
        v = [list(map(float, l.split()[1:4])) for l in data.decode().splitlines() if l.strip().startswith('vertex')]
        return np.array(v).reshape(-1, 3, 3)
    n = struct.unpack('<I', data[80:84])[0]
    a = np.frombuffer(data[84:84 + n * 50], dtype=np.dtype([('n', '<3f4'), ('v', '<9f4'), ('a', '<u2')]))
    return a['v'].reshape(-1, 3, 3).astype(float)

def volume(t):
    return abs(np.einsum('ij,ij->i', t[:, 0], np.cross(t[:, 1], t[:, 2])).sum()) / 6

if __name__ == '__main__':
    t = load(sys.argv[1])
    v = volume(t) if len(t) else 0.0
    ok = v < 0.5
    print(f"{sys.argv[2]}: overlap {v:.2f} mm^3 {'OK' if ok else 'CLASH'}")
    if not ok: sys.exit(1)
