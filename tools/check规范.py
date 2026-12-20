import requests, urllib3, json
urllib3.disable_warnings()

s = requests.Session()
base = 'http://192.168.1.10:5027'

# ========================================
# Step 1: 规范流程 — 先查 SYNO.API.Info 拿 path/maxVersion
# ========================================
print("=== Step 1: SYNO.API.Info query=all (拿核心 API 的真实 path/version) ===")
info = s.get(f'{base}/webapi/query.cgi', params={
    'api': 'SYNO.API.Info', 'method': 'query', 'version': 1, 'query': 'all'
}, timeout=10).json()
apis = info.get('data', {})

targets = [
    'SYNO.API.Auth',
    'SYNO.Core.System',
    'SYNO.Core.System.Utilization',
    'SYNO.Storage.CGI.Storage',
    'SYNO.Docker.Container',
]
for t in targets:
    meta = apis.get(t, {})
    print(f"  {t}")
    print(f"    path={meta.get('path', '?')}  min={meta.get('minVersion', '?')}  max={meta.get('maxVersion', '?')}")

# ========================================
# Step 2: 规范登录 — 用查到的 version/path, enable_syno_token
# ========================================
auth_meta = apis['SYNO.API.Auth']
auth_path = auth_meta['path']
auth_max_ver = auth_meta['maxVersion']

print(f"\n=== Step 2: 规范登录 path={auth_path} version={auth_max_ver} ===")
login_resp = s.get(f'{base}/webapi/{auth_path}', params={
    'api': 'SYNO.API.Auth',
    'version': auth_max_ver,
    'method': 'login',
    'account': 'your_account',
    'passwd': 'your_password',
    'session': 'DSM',
    'format': 'sid',
    'enable_syno_token': 'yes',
}, timeout=10).json()

print(f"  success={login_resp.get('success')}")
data = login_resp.get('data', {})
sid = data.get('sid', '')
syno_token = data.get('synotoken', data.get('SynoToken', ''))
print(f"  sid={sid[:20]}...  syno_token={syno_token[:20] if syno_token else '(none)'}")

headers = {}
if syno_token:
    headers['X-SYNO-TOKEN'] = syno_token

def api_call(name, method, extra_params=None):
    meta = apis.get(name, {})
    path = meta.get('path', 'entry.cgi')
    max_v = meta.get('maxVersion', 1)
    params = {'api': name, 'method': method, 'version': max_v, '_sid': sid}
    if extra_params:
        params.update(extra_params)
    h = headers.copy()
    if syno_token:
        params['SynoToken'] = syno_token
    url = f'{base}/webapi/{path}'
    resp = s.get(url, params=params, headers=h, timeout=10).json()
    return resp

# ========================================
# Step 3: 确认硬盘维度字段 — disk 级别的容量
# ========================================
print("\n=== Step 3: Storage.load_info (硬盘维度字段) ===")
storage_resp = api_call('SYNO.Storage.CGI.Storage', 'load_info')
disks = storage_resp.get('data', {}).get('disks', [])

for d in disks:
    size_total = int(d.get('size_total', '0'))
    print(f"  disk={d.get('id')}")
    print(f"    name={d.get('name')}  model={d.get('model')}  vendor={d.get('vendor','').strip()}")
    print(f"    size_total={size_total/1024**3:.1f}GB  temp={d.get('temp')}C")
    print(f"    status={d.get('status')}  smart={d.get('smart_status')}  allocation_role={d.get('allocation_role')}")
    print(f"    used_by={d.get('used_by')}")
    # Utilization.get 里有每块盘的 IO 利用率
    print()

# Utilization 里的 disk.utilization
util_resp = api_call('SYNO.Core.System.Utilization', 'get')
util_disks = util_resp.get('data', {}).get('disk', {}).get('disk', [])
print("  Utilization 每块盘 IO 利用率:")
for ud in util_disks:
    print(f"    {ud.get('display_name')} ({ud.get('device')}): util={ud.get('utilization')}%  read={ud.get('read_byte')}  write={ud.get('write_byte')}")

# ========================================
# Step 4: 测试 docker-socket-proxy (HTTP API)
# ========================================
print("\n=== Step 4: docker-socket-proxy @ 192.168.1.10:2375 ===")
docker_base = 'http://192.168.1.10:2375'

# 4a: ping
try:
    r = requests.get(f'{docker_base}/_ping', timeout=5)
    print(f"  GET /_ping => {r.status_code} body={r.text}")
except Exception as e:
    print(f"  GET /_ping => FAILED: {e}")

# 4b: version
try:
    r = requests.get(f'{docker_base}/v1.45/version', timeout=5)
    print(f"  GET /version => {r.status_code}")
    if r.status_code == 200:
        v = r.json()
        print(f"    DockerVersion={v.get('Version')}  ApiVersion={v.get('ApiVersion')}  OS={v.get('Os')}")
except Exception as e:
    print(f"  GET /version => FAILED: {e}")

# 4c: containers/json (all)
try:
    r = requests.get(f'{docker_base}/v1.45/containers/json?all=1', timeout=5)
    print(f"  GET /containers/json => {r.status_code}")
    if r.status_code == 200:
        containers = r.json()
        print(f"    total containers: {len(containers)}")
        running = stopped = error = other = 0
        for c in containers:
            state = c.get('State', 'unknown')
            status = c.get('Status', '')
            names = c.get('Names', ['?'])[0]
            short_img = c.get('Image', '?').split(':')[0][:24]
            print(f"      {state:12s}  {short_img:24s}  {names}")
            if state == 'running': running += 1
            elif state == 'exited': stopped += 1
            elif state == 'created': stopped += 1
            elif state == 'paused': other += 1
            elif state == 'restarting': error += 1
            else: other += 1
        print(f"    => running={running}  stopped/exit={stopped}  error={error}  other={other}")
except Exception as e:
    print(f"  GET /containers/json => FAILED: {e}")

# ========================================
# Logout
# ========================================
s.get(f'{base}/webapi/entry.cgi', params={
    'api': 'SYNO.API.Auth', 'method': 'logout', 'version': 3,
    'session': 'DSM', '_sid': sid
}, timeout=10)
print("\nDone.")