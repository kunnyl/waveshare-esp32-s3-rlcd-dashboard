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

print("=== 1. Docker.Container 各种 method ===")
for m in ['list', 'info', 'get']:
    resp = call('SYNO.Docker.Container', m, 1)
    err_code = resp.get('error', {}).get('code', '?')
    print(f"  Docker.Container.{m}: error_code={err_code}  success={resp.get('success')}")

print("\n=== 2. SYNO.Core.Package list (看 Container Manager) ===")
resp = call('SYNO.Core.Package', 'list', 2)
pkgs = resp.get('data', {}).get('packages', [])
for p in pkgs:
    name = p.get('name', '')
    status = p.get('status', '')
    dname = p.get('display_name', '')
    shortname = p.get('shortname', '')
    if any(x in (name + dname + shortname).lower() for x in ['docker', 'container', 'manager']):
        print(f"  name={name}  display_name={dname}  shortname={shortname}  status={status}")

print("\n=== 3. query.cgi 所有 Docker/Container API ===")
info = s.get(base + '/webapi/query.cgi', params={
    'api': 'SYNO.API.Info', 'method': 'query', 'version': 1,
    'query': 'all', '_sid': sid
}, timeout=10).json()
apis = info.get('data', {})
for k in sorted(apis.keys()):
    if 'Docker' in k or 'Container' in k:
        meta = apis[k]
        print(f"  {k}: path={meta.get('path')}  v{meta.get('minVersion')}-{meta.get('maxVersion')}")

print("\n=== 4. DownloadStation (已授权应用，对比) ===")
resp = call('SYNO.DownloadStation.Task', 'list', 3, {'limit': 5, 'offset': 0})
err_code = resp.get('error', {}).get('code', '?')
print(f"  DownloadStation.Task.list: error_code={err_code}  success={resp.get('success')}")
if resp.get('success'):
    tasks = resp.get('data', {}).get('tasks', [])
    print(f"  tasks count: {len(tasks)}")

# logout
s.get(base + '/webapi/entry.cgi', params={
    'api': 'SYNO.API.Auth', 'method': 'logout', 'version': 3,
    'session': 'DSM', '_sid': sid
}, timeout=10)
print("\nDone.")