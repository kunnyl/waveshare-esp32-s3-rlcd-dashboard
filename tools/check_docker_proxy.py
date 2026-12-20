import requests, urllib3, json
urllib3.disable_warnings()

docker_base = 'http://192.168.1.10:2375'

print("=== docker-socket-proxy 探测 ===")

tests = [
    ('GET', '/_ping', None),
    ('GET', '/version', None),
    ('GET', '/v1.45/version', None),
    ('GET', '/v1.43/version', None),
    ('GET', '/v1.41/version', None),
    ('GET', '/v1.45/containers/json', {'all': '1'}),
    ('GET', '/v1.45/containers/json', {'all': '1', 'limit': '100'}),
    ('GET', '/containers/json', {'all': '1'}),
    ('GET', '/v1.45/containers/json', None),
    ('GET', '/info', None),
    ('GET', '/v1.45/info', None),
    ('GET', '/v1.45/images/json', None),
]

for method, path, params in tests:
    try:
        r = requests.get(f'{docker_base}{path}', params=params, timeout=5)
        body = r.text[:120] if r.text else ''
        print(f"  {method} {path}{(' '+str(params)) if params else ''}  =>  {r.status_code}  {body}")
    except Exception as e:
        print(f"  {method} {path}  =>  FAILED: {type(e).__name__}")

print("\n=== 试试 /v1.45/containers/json?all=1 详细头 ===")
try:
    r = requests.get(f'{docker_base}/v1.45/containers/json', params={'all': '1'}, timeout=5)
    print(f"  status={r.status_code}")
    print(f"  headers={dict(r.headers)}")
    print(f"  body={r.text[:500]}")
except Exception as e:
    print(f"  FAILED: {e}")