import {vault} from './vault.js';
// Version 1 remains owner-only. Version 2 uses separate member histories.
import {homepage,files} from './homepage.js';
import {release} from './release.js';
const json = (body, status = 200) => Response.json(body, {
  status, headers: {"Cache-Control":"private, no-store"}
});
const platform = /^(linux|windows)-amd64$/;
const download = /^\/v1\/updates\/(linux-amd64|windows-amd64)\/(manifest\.json|pulse\.deb|Pulse\.exe)$/;

export function validRun(r) {
  return r && Object.keys(r).sort().join() === 'platform,profile,values,version' &&
    platform.test(r.platform) && typeof r.platform === 'string' &&
    typeof r.version === 'string' && /^\d{1,4}\.\d{1,4}\.\d{1,4}$/.test(r.version) &&
    ['Quick','Extended'].includes(r.profile) &&
    Array.isArray(r.values) && r.values.length === 12 &&
    r.values.some(x => x !== null) &&
    r.values.every(x => x === null || (Number.isFinite(x) && x > 0 && x <= 1e15));
}

async function authorized(request, token) {
  if (!token || token.length < 32) return false;
  const supplied = request.headers.get('Authorization') || '';
  const hash = s => crypto.subtle.digest('SHA-256', new TextEncoder().encode(s));
  const [a,b] = await Promise.all([hash(supplied),hash('Bearer '+token)]);
  return crypto.subtle.timingSafeEqual(a,b);
}

export default {
  async fetch(req, env) {
    const path = new URL(req.url).pathname;
    if (req.method === 'GET' && path === '/') return homepage();
    if (req.method === 'GET' && path === '/health') {
      return json({service:'pulse-benchmark',status:'ok'});
    }
    if (req.method === 'GET' && download.test(path)) {
      // Local/staged uploads can supply Static Assets. The public deployment
      // uses immutable GitHub packages and signed manifests bundled with code.
      let res;
      if (env.ASSETS) {
        res = await env.ASSETS.fetch(req);
      } else {
        const [,os,file] = download.exec(path);
        const entry = release[os];
        if (file === 'manifest.json') return json(entry.manifest);
        if (file !== entry.artifact) return json({error:'No release'},404);
        // Do not forward any incoming cookies, credentials or query strings.
        res = await fetch(files + '/' + entry.filename, {redirect:'manual'});
      }
      if (res.status !== 200) return json({error:'No release'},404);
      return new Response(res.body,{headers:{
        'Content-Type':path.endsWith('.json')?'application/json':'application/octet-stream',
        'Cache-Control':'no-cache', 'X-Content-Type-Options':'nosniff'
      }});
    }
    if (env.PRIVATE_LIMIT && (path.startsWith('/v3/') || path.startsWith('/v2/') || path.startsWith('/v1/results'))) {
      const key = req.headers.get('CF-Connecting-IP') || 'local';
      const {success} = await env.PRIVATE_LIMIT.limit({key});
      if (!success) return json({error:'Too many requests'},429);
    }
    if (path.startsWith('/v3/')) return vault(req,env,path);
    if (path.startsWith("/v2/")) return community(req,env,new URL(req.url));
    const route = /^\/v1\/results(?:\/([0-9a-f-]{36}))?$/.exec(path);
    if (!route) return json({error:'Unknown route'},404);
    if (!await authorized(req,env.PULSE_RESULTS_TOKEN)) return json({error:'Unauthorized'},401);
    if (req.method==='POST' && !route[1]) {
      if (!req.headers.get('Content-Type')?.startsWith('application/json')) return json({error:'Expected JSON'},415);
      const length = Number(req.headers.get('Content-Length'));
      if (!length || length>2048) return json({error:'Expected 1–2048 bytes'},413);
      const body = await req.json().catch(()=>null);
      if (!validRun(body)) return json({error:'Invalid report'},400);
      const id=crypto.randomUUID();
      await env.DB.prepare('INSERT INTO runs (id,created,body) VALUES (?, ?, ?)')
        .bind(id,Date.now(),JSON.stringify(body)).run();
      return json({id},201);
    }
    if (req.method==='GET' && !route[1]) {
      const rows=await env.DB.prepare('SELECT id,created,body FROM runs ORDER BY created DESC LIMIT 100').all();
      return json(rows.results.map(({id,created,body})=>({id,created,...JSON.parse(body)})));
    }
    if (req.method==='DELETE' && route[1]) {
      const result=await env.DB.prepare('DELETE FROM runs WHERE id=?').bind(route[1]).run();
      return result.meta.changes ? json({deleted:true}) : json({error:'Unknown run'},404);
    }
    return json({error:'Unsupported method'},405);
  }
};

// An operator assigns each member a stable, private account key and a distinct
// random token. No account key, token, or run ID is exposed on the board.
async function member(req, env) {
  let members;
  try { members = JSON.parse(env.PULSE_MEMBERS || '{}'); }
  catch { return null; }
  if (!members || typeof members !== 'object' || Array.isArray(members)) return null;
  let account = await authorized(req, env.PULSE_RESULTS_TOKEN) ? 'owner' : null;
  for (const [name,token] of Object.entries(members)) {
    if (name !== 'owner' && /^[A-Za-z0-9_-]{1,40}$/.test(name) && typeof token === 'string'
        && await authorized(req,token)) {
      if (account) return null;
      account = name;
    }
  }
  return account;
}

const validID = s => /^[a-f0-9]{64}$/.test(s);
const validTest = n => Number.isInteger(n) && n >= 1 && n <= 12;
const bad = () => json({error:'Invalid request'},400);
async function community(req,env,url) {
  const account = await member(req,env);
  if (!account) return json({error:'Unauthorized'},401);
  const db=env.DB, path=url.pathname, q=url.searchParams;
  const route = /^\/v2\/history\/([a-f0-9]{64})(\/share)?$/.exec(path);
  if (req.method === 'GET' && path === '/v2/history') {
    const after = q.get('after') || '';
    if (after && !validID(after)) return bad();
    const rows = await db.prepare(
      'SELECT id, recorded, body FROM history WHERE account=? AND id>? ORDER BY id LIMIT 100'
    ).bind(account,after).all();
    return json(rows.results.map(({id,recorded,body})=>({id,recorded,...JSON.parse(body)})));
  }
  if (req.method === 'GET' && path === '/v2/board') {
    const test=Number(q.get('test')), os=q.get('platform'), profile=q.get('profile'), version=q.get('version');
    if (!validTest(test) || !platform.test(os) || !['Quick','Extended'].includes(profile) ||
        !/^\d{1,4}\.\d{1,4}\.\d{1,4}$/.test(version)) return bad();
    const direction=test===8?'ASC':'DESC';
    const rows=await db.prepare(
      `SELECT model,value,account=? AS mine FROM shared
       WHERE platform=? AND profile=? AND version=? AND test=?
       ORDER BY value ${direction}, model, account LIMIT 100`
    ).bind(account,os,profile,version,test).all();
    return json(rows.results);
  }
  if (req.method==='DELETE' && route) {
    const sql = route[2] ? 'DELETE FROM shared WHERE account=? AND run=?'
                         : 'DELETE FROM history WHERE account=? AND id=?';
    const result=await db.prepare(sql).bind(account,route[1]).run();
    return json({removed:result.meta.changes});
  }
  if (req.method!=='POST' || !(path==='/v2/history'||route?.[2])) return json({error:'Unknown route'},404);
  const length = Number(req.headers.get('Content-Length'));
  if (!length || length>2048 || !req.headers.get('Content-Type')?.startsWith('application/json')) return bad();
  const data=await req.json().catch(()=>null);
  if (!data || typeof data!=='object') return bad();
  if (path==='/v2/history') {
    const {recorded,...r}=data;
    if (!validRun(r) || typeof recorded!=='string' ||
        !/^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d$/.test(recorded) ||
        !Number.isFinite(Date.parse(recorded+'Z'))) return bad();
    const body=JSON.stringify({platform:r.platform,profile:r.profile,version:r.version,values:r.values});
    const hash=await crypto.subtle.digest('SHA-256',new TextEncoder().encode(recorded+body));
    const id=Array.from(new Uint8Array(hash),n=>n.toString(16).padStart(2,'0')).join('');
    await db.prepare('INSERT OR IGNORE INTO history(account,id,recorded,body) VALUES(?,?,?,?)')
      .bind(account,id,recorded,body).run();
    return json({id});
  }
  const {test,model}=data;
  if (!validTest(test) || typeof model!=='string' || !/^[A-Za-z0-9][A-Za-z0-9 ._()+/-]{0,63}$/.test(model)) return bad();
  const row=await db.prepare('SELECT body FROM history WHERE account=? AND id=?').bind(account,route[1]).first();
  if (!row) return json({error:'Unknown run'},404);
  const r=JSON.parse(row.body), value=r.values[test-1];
  if (value===null) return bad();
  await db.prepare('INSERT OR REPLACE INTO shared(account,run,test,model,value,platform,profile,version) VALUES(?,?,?,?,?,?,?,?)')
    .bind(account,route[1],test,model,value,r.platform,r.profile,r.version).run();
  return json({test,model,value});
}
