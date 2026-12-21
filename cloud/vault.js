// Each client generates a random capability. Distinct from member/owner auth.
// The separate encryption key never crosses the network.
const reply = (value,status=200) => Response.json(value,{
  status,headers:{'Cache-Control':'private, no-store'}
});
export async function vault(req,env,path) {
  const match=/^\/v3\/vault\/(suite|orbit|stress)$/.exec(path);
  if (!match) return reply({error:'Unknown route'},404);
  const kind=match[1];
  const auth=req.headers.get('Authorization')||'';
  if (!/^Bearer device_[0-9a-f]{64}$/.test(auth)) return reply({error:'Device key required'},401);
  const digest=await crypto.subtle.digest('SHA-256',new TextEncoder().encode(auth));
  const account=Array.from(new Uint8Array(digest),b=>b.toString(16).padStart(2,'0')).join('');
  const db=env.DB;
  if(req.method==='GET'){
    const rows=await db.prepare('SELECT item,sealed FROM vault WHERE account=? AND kind=? ORDER BY seq DESC LIMIT 20')
      .bind(account,kind).all();
    return reply(rows.results);
  }
  if(req.method==='DELETE'){
    const result=await db.prepare('DELETE FROM vault WHERE account=? AND kind=?').bind(account,kind).run();
    return reply({removed:result.meta.changes});
  }
  if(req.method!=='POST')return reply({error:'Unsupported method'},405);
  const length=Number(req.headers.get('Content-Length'));
  if(!length || length>8400)return reply({error:'Invalid size'},413);
  if(req.headers.get('Content-Type')!=='application/json')return reply({error:'Expected JSON'},415);
  const data=await req.json().catch(()=>null);
  if(!data || Object.keys(data).sort().join()!=='item,sealed' ||
      typeof data.item!=='string'||!/^[a-f0-9]{64}$/.test(data.item)||
      typeof data.sealed!=='string'||!/^[a-zA-Z0-9_-]{39,8192}$/.test(data.sealed))
    return reply({error:'Invalid record'},400);
  await db.batch([
    db.prepare('INSERT OR IGNORE INTO vault(account,kind,item,sealed) VALUES(?,?,?,?)')
      .bind(account,kind,data.item,data.sealed),
    db.prepare('DELETE FROM vault WHERE account=? AND kind=? AND seq IN (SELECT seq FROM vault WHERE account=? AND kind=? ORDER BY seq DESC LIMIT -1 OFFSET 20)')
      .bind(account,kind,account,kind)
  ]);
  return reply({saved:data.item});
}
