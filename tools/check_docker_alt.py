import requests, urllib3, json
urllib3.disable_warnings()

s = requests.Session()
base = 'http://192.168.1.10:5027'

r = s.get(base + '/webapi/entry.cgi', params={
    'api': 'SYNO.API.Auth', 'method': 'login', 'version': 7,
    'account': 'your_account', 'passwd': 'your_password',
    'session': 'DSM', 'format': 'cookie'
}, timeout=10)
sid = r.json()['data']['sid']

def call(a, m, v, extra=None):
    params = {'api': a, 'method': m, 'version': v, '_sid': sid}
    if extra:
        params.update(extra)
    return s.get(base + '/webapi/entry.cgi', params=params, timeout=10).json()

# === 替代方案 A: SYNO.Core.Package.list 拿 Container Manager 状态 ===
print("=== 方案 A: SYNO.Core.Package.list (Container Manager 完整字段) ===")
resp = call('SYNO.Core.Package', 'list', 2)
pkgs = resp.get('data', {}).get('packages', [])
for p in pkgs:
    name = p.get('name', '')
    if 'container' in name.lower() or 'docker' in name.lower():
        print(json.dumps(p, indent=2, ensure_ascii=False))

# === 替代方案 B: SYNO.Core.System.Info 看有没有 docker 相关 ===
print("\n=== 方案 B: System.Info 完整字段 ===")
resp = call('SYNO.Core.System', 'info', 3)
info = resp.get('data', {})
interesting = {k: info[k] for k in sorted(info.keys()) if k not in ['time', 'up_time', 'firmware_date', 'serial', 'sata_dev', 'usb_dev', 'external_pci_slot_info', 'fan_list', 'gpu']}
print(json.dumps(interesting, indent=2, ensure_ascii=False))

# === 替代方案 C: SYNO.Core.BackgroundTask (看有没有 docker 容器状态) ===
print("\n=== 方案 C: BackgroundTask ===")
resp = call('SYNO.Core.BackgroundTask', 'list', 1)
print(json.dumps(resp, indent=2, ensure_ascii=False)[:2000])

# === 方案 D: Storage.load_info 完整硬盘数据 用来梳理 disk vs volume ===
print("\n=== 方案 D: Storage.load_info (disk ↔ volume 关系) ===")
resp = call('SYNO.Storage.CGI.Storage', 'load_info', 1)
data = resp.get('data', {})

print("\n--- disks[] 关键字段 ---")
for d in data.get('disks', []):
    print(f"  disk={d.get('id')}  name={d.get('name')}  model={d.get('model','')[:22]:22s}  temp={d.get('temp')}C  status={d.get('status'):8s}  smart={d.get('smart_status'):8s}  allocation_role={d.get('allocation_role')}  size_total={int(d.get('size_total',0))/1024**3:.1f}GB")

print("\n--- volumes[] 关键字段 ---")
for v in data.get('volumes', []):
    size = v.get('size', {})
    total_b = int(size.get('total', '0'))
    used_b = int(size.get('used', '0'))
    print(f"  vol={v.get('id'):12s}  path={v.get('vol_path'):10s}  raidType={v.get('raidType'):10s}  status={v.get('status'):8s}  pool={v.get('pool_path',''):10s}  used={used_b/1024**3:.1f}GB / total={total_b/1024**3:.1f}GB  ({used_b/max(total_b,1)*100:.0f}%)")

print("\n--- storagePools[] (磁盘池) ---")
for p in data.get('storagePools', []):
    print(f"  pool={p.get('pool_name', ''):10s}  used_by={p.get('used_by', ''):16s}  raidType={p.get('raid_type', ''):10s}  disks={p.get('disks', [])}")

# logout
s.get(base + '/webapi/entry.cgi', params={
    'api': 'SYNO.API.Auth', 'method': 'logout', 'version': 3,
    'session': 'DSM', '_sid': sid
}, timeout=10)
print("\nDone.")