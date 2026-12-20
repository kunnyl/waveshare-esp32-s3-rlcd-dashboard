import requests, urllib3, json
urllib3.disable_warnings()
s = requests.Session()
base = 'http://192.168.1.10:5027'

r = s.get(base + '/webapi/entry.cgi', params={
    'api':'SYNO.API.Auth','method':'login','version':7,
    'account':'your_account','passwd':'your_password',
    'session':'DSM','format':'cookie'
}, timeout=10)
sid = r.json()['data']['sid']

def call(a,m,v,**kw):
    return s.get(base + '/webapi/entry.cgi',
                 params={'api':a,'method':m,'version':v,'_sid':sid,**kw},
                 timeout=10).json()

print('=== 3. System Info ===')
r = call('SYNO.Core.System','info',3)
d = r['data']
for k in sorted(d.keys()):
    v = d[k]
    if isinstance(v, (str,int,float,bool,type(None))):
        print('  %s = %s' % (k, v))
    elif isinstance(v, list):
        print('  %s = list(%d items) = %s' % (k, len(v), str(v[:3])))
    else:
        print('  %s = %s' % (k, str(v)[:200]))

print('\n=== 4. Utilization ===')
r = call('SYNO.Core.System.Utilization','get',1)
d = r['data']
cpu = d['cpu']
ct = cpu['user_load']+cpu['system_load']+cpu['other_load']
print('  cpu total = %d%%  (user=%s sys=%s other=%s)' % (ct, cpu['user_load'], cpu['system_load'], cpu['other_load']))
print('  cpu FULL = ' + json.dumps(cpu))
print('  memory FULL = ' + json.dumps(d['memory']))
for n in d['network']:
    rx = n['rx']/1024/1024
    tx = n['tx']/1024/1024
    print('  network.%s: rx=%.2fMB/s tx=%.2fMB/s' % (n['device'], rx, tx))
print('  KEYS = ' + str(sorted(d.keys())))

print('\n=== 5. Storage ===')
r = call('SYNO.Storage.CGI.Storage','load_info',1)
d = r['data']
print('  TOP KEYS = ' + str(sorted(d.keys())))
for disk in d['disks']:
    print('  disk[%s] name=%s temp=%sC status=%s smart=%s size=%.1fGB' % (
        disk['id'], disk['name'], disk['temp'],
        disk['status'], disk['smart_status'], disk['size']/1024**3))
print('  disk[0] ALL FIELDS = ' + str(sorted(d['disks'][0].keys())))
for vol in d['volumes']:
    u=vol['size']['used']; t=vol['size']['total']; p=u/t*100 if t else 0
    print('  vol[%s] status=%s %.1f/%.1fGB (%.1f%%) fs=%s' % (
        vol['id'], vol['status'], u/1024**3, t/1024**3, p, vol['fs_type']))
print('  vol[0] ALL FIELDS = ' + str(sorted(d['volumes'][0].keys())))

# 看有没有 storage_usage / ssd_cache / hdd_temp 等额外字段
others = {k:v for k,v in d.items() if k not in ('disks','volumes')}
if others:
    print('  OTHER STORAGE KEYS = ' + str(list(others.keys())))

print('\n=== 6. Docker ===')
r = call('SYNO.Docker.Container','list',1)
if r['success']:
    data = r.get('data',{})
    if isinstance(data, dict):
        containers = data.get('containers',[])
    elif isinstance(data, list):
        containers = data
    else:
        containers = []
    run = sum(1 for c in containers if str(c.get('state','')).lower()=='running')
    stop = sum(1 for c in containers if str(c.get('state','')).lower() in ('stopped','exited'))
    err = sum(1 for c in containers if str(c.get('state','')).lower() in ('error','unhealthy'))
    print('  total=%d running=%d stopped=%d err=%d' % (len(containers), run, stop, err))
    if containers:
        print('  c[0] ALL FIELDS = ' + str(sorted(containers[0].keys())))
        for c in containers[:5]:
            print('    %s: state=%s health=%s' % (c.get('name','?'), c.get('state'), c.get('health','-')))
else:
    print('  FAIL: ' + str(r))

call('SYNO.API.Auth','logout',3,session='DSM')
print('\nDone.')