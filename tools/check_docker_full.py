import requests, urllib3, json
urllib3.disable_warnings()

docker_base = 'http://192.168.1.10:2375'

print("=== docker-socket-proxy: /containers/json?all=1 ===")
r = requests.get(f'{docker_base}/containers/json', params={'all': '1'}, timeout=10)
containers = r.json()

print(f"total: {len(containers)}")

running = stopped = error = created = other = 0
for c in containers:
    cid = c.get('Id', '?')[:12]
    names = c.get('Names', ['?'])[0].lstrip('/')
    state = c.get('State', '?')
    status = c.get('Status', '?')
    image = c.get('Image', '?')
    short_img = image.split(':')[0].split('/')[-1][:28]

    tag = ''
    if state == 'running':
        running += 1; tag = '✅'
    elif state in ('exited', 'stopped'):
        stopped += 1; tag = '⏹'
    elif state == 'error':
        error += 1; tag = '❌'
    elif state == 'created':
        created += 1; tag = '🆕'
    else:
        other += 1; tag = '❓'

    print(f"  {tag} {state:12s}  {cid}  {short_img:28s}  {names}")

print(f"\n汇总: running={running}  stopped/exited={stopped}  error={error}  created={created}  other={other}")
print(f"      总计={running+stopped+error+created+other}")

# 再试 version endpoint 完整输出
print("\n=== /version 完整 ===")
r2 = requests.get(f'{docker_base}/version', timeout=5)
v = r2.json()
print(json.dumps(v, indent=2, ensure_ascii=False))