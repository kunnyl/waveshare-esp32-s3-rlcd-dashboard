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
    resp = s.get(base + '/webapi/entry.cgi', params=params, timeout=10).json()
    err = resp.get('error', {})
    code = err.get('code', '?')
    msgs = err.get('errors', {})
    return resp, code, msgs

# === 1. Package list 全量 ===
print("=== 1. SYNO.Core.Package.list v2 全包 ===")
resp, code, msgs = call('SYNO.Core.Package', 'list', 2)
print(f"  err={code}  success={resp.get('success')}")
pkgs = resp.get('data', {}).get('packages', [])
print(f"  total pkgs: {len(pkgs)}")
for p in pkgs:
    name = p.get('name', '')
    dname = p.get('display_name', '')
    status = p.get('status', '')
    running = p.get('running', '')
    enabled = p.get('enabled', '')
    ver = p.get('version', '')
    autorun = p.get('autostart', '')
    print(f"    {name:30s} display={dname:20s} status={status:8s} running={str(running):5s} enabled={str(enabled):5s} ver={ver}")

# === 2. Package.Server v2 ===
print("\n=== 2. SYNO.Core.Package.Server list v2 ===")
resp, code, msgs = call('SYNO.Core.Package.Server', 'list', 2)
print(f"  err={code}  success={resp.get('success')}")
pkgs2 = resp.get('data', {}).get('packages', resp.get('data', []))
print(f"  count: {len(pkgs2) if isinstance(pkgs2, list) else 'dict'}")
if isinstance(pkgs2, list):
    for p in pkgs2:
        name = p.get('name', p.get('id', ''))
        status = p.get('status', '')
        print(f"    {name:30s}  status={status}")

# === 3. DownloadStation 试 version 1 ===
print("\n=== 3. DownloadStation 各 version/method ===")
for v in [1, 2, 3]:
    for m in ['list', 'tasks', 'get']:
        resp, code, msgs = call('SYNO.DownloadStation.Task', m, v, {'limit': 5, 'offset': 0})
        if resp.get('success'):
            print(f"  v={v} method={m}: SUCCESS!  data_keys={list(resp.get('data', {}).keys())[:5]}")
        else:
            print(f"  v={v} method={m}: err={code}")

# === 4. 查下 DSM 错误码语义 ===
print("\n=== DSM 错误码参考 ===")
print("  100 = Unknown error / 一般错误")
print("  101 = Missing parameter / 缺少参数")
print("  102 = Invalid parameter / 参数无效")
print("  103 = Operation not supported / 操作不支持 (method 不存在)")
print("  107 = Method not found / 方法未找到")
print("  114 = Permission denied / 无权访问该 API 或应用未运行")
print("  400 = No such account")
print("  401 = Wrong password")
print("  402 = Account disabled")
print("  403 = Permission denied (need admin)")
print("  407 = App not running / 应用未运行")

# logout
s.get(base + '/webapi/entry.cgi', params={
    'api': 'SYNO.API.Auth', 'method': 'logout', 'version': 3,
    'session': 'DSM', '_sid': sid
}, timeout=10)
print("\nDone.")