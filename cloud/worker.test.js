import test from 'node:test';
import assert from 'node:assert/strict';
import {validRun} from './worker.js';
test('only the four permitted fields and bounded numeric measurements are accepted',()=>{
 const report={version:'3.1.0',platform:'linux-amd64',profile:'Extended',values:Array(12).fill(1)};
 assert.ok(validRun(report));
 for(const change of [{who:'test'},{values:[0]},{values:Array(12).fill(null)},{values:Array(12).fill(-1)},{version:'a'},{platform:'some-pc'},{profile:'custom'}])assert.ok(!validRun({...report,...change}));
});

import worker from './worker.js';
const send = (path, env = {}, method = 'GET') =>
  worker.fetch(new Request('https://example.com' + path, {method}), env);

test('public homepage and liveness do not touch the database or disclose credentials', async () => {
  const env = {PULSE_RESULTS_TOKEN:'private'.repeat(10)};
  const home = await send('/', env);
  assert.match(home.headers.get('Content-Security-Policy'), /frame-ancestors 'none'/);
  const html = await home.text();
  assert.match(html, /Pulse-3.3-Windows-x64.zip/);
  assert.match(html, /pulse-benchmark_3.3.0-1_amd64.deb/);
  assert.ok(!html.includes(env.PULSE_RESULTS_TOKEN));
  assert.deepEqual(await (await send('/health',env)).json(), {service:'pulse-benchmark',status:'ok'});
});

test('anonymous requests cannot read or change results, including shared rankings', async () => {
  for (const path of ['/v1/results','/v2/board','/v2/history','/v2/history/'+'a'.repeat(64)+'/share']) {
    for (const method of ['GET','POST','DELETE']) {
      const res = await send(path, {}, method);
      assert.equal(res.status,401);
      assert.equal(res.headers.get('Cache-Control'),'private, no-store');
    }
  }
  assert.equal((await send('/.dev.vars')).status,404);
  assert.equal((await send('/v2/history',{PRIVATE_LIMIT:{limit:async()=>({success:false})}})).status,429);
});

import {release} from './release.js';
import {files} from './homepage.js';
test('public feed pins both platforms and forwards no client headers', async (t) => {
  const mock=t.mock.method(globalThis,'fetch',async () => new Response('package'));
  for (const [os,entry] of Object.entries(release)) {
    const path='/v1/updates/'+os+'/';
    const manifest=await send(path+'manifest.json');
    assert.deepEqual(await manifest.json(),entry.manifest);
    const response=await worker.fetch(new Request('https://example.com'+path+entry.artifact+'?foo=bar',
      {headers:{Authorization:'Bearer private'}}),{});
    assert.equal(await response.text(),'package');
    assert.deepEqual(mock.mock.calls.at(-1).arguments,[files+'/'+entry.filename,{redirect:'manual'}]);
    const invalid=entry.artifact==='pulse.deb'?'Pulse.exe':'pulse.deb';
    assert.equal((await send(path+invalid)).status,404);
  }
});

test('device records require a dedicated capability and a bounded sealed body', async () => {
  assert.equal((await send('/v3/vault/suite')).status,401);
  assert.equal((await send('/v3/vault/owner')).status,404);
  const req=new Request('https://example.com/v3/vault/suite',{
    method:'POST',headers:{Authorization:'Bearer device_'+'a'.repeat(64),'Content-Type':'application/json','Content-Length':'14'},
    body:'{"clear":true}'});
  assert.equal((await worker.fetch(req,{})).status,400);
  assert.equal((await send('/v3/vault/suite',{PRIVATE_LIMIT:{limit:async()=>({success:false})}})).status,429);
});
