// Single-owner storage. No embedded client credentials or public scores.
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
    if (req.method === 'GET' && download.test(path)) {
      const res = await env.ASSETS.fetch(req);
      if (res.status !== 200) return json({error:'No release'},404);
      return new Response(res.body,{headers:{
        'Content-Type':path.endsWith('.json')?'application/json':'application/octet-stream',
        'Cache-Control':'no-cache', 'X-Content-Type-Options':'nosniff'
      }});
    }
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
