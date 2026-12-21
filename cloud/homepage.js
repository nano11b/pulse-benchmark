// Keep first installs and the public verification key tied to immutable GitHub objects.
export const build = 'aa0f866938b8e92e56a2bf7ddbf222b7ba066223';
const repo = 'https://github.com/nano11b/pulse-benchmark';
export const files = 'https://raw.githubusercontent.com/nano11b/pulse-benchmark/' + build;
const source = repo + '/tree/93727e9fd1e0c535aece3e85f6c7915a7a9ffdb4';

export function homepage() {
  return new Response(`<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="color-scheme" content="dark">
<title>Pulse Benchmark · Desktop downloads</title>
<style>
*{box-sizing:border-box}body{background:#0e1116;color:#eff3f6;font:16px/1.55 system-ui,sans-serif;margin:0}
main{max-width:850px;margin:auto;padding:clamp(24px,7vw,72px) 24px}
header,footer{display:flex;gap:18px;flex-wrap:wrap;align-items:center;justify-content:space-between}
strong{display:flex;align-items:center;font-size:24px;gap:12px}svg{width:43px;stroke:#bcf86e;stroke-width:3;fill:none}
h1{font-size:clamp(34px,6vw,55px);line-height:1.09;letter-spacing:-.04em;margin:64px 0 16px}
p,small{color:#b3bfce;max-width:68ch}a{color:#bcf86e;text-underline-offset:4px}
section{display:flex;gap:16px;flex-wrap:wrap;margin:32px 0 16px}
section a{flex:1 1 260px;background:#1a212b;color:white;border:1px solid #384453;padding:24px;border-radius:14px;font-size:21px;font-weight:650;text-decoration:none}
section a:hover,section a:focus{border-color:#bcf86e}span{float:right;color:#bcf86e}
small{display:block;font:14px/1.6 system-ui,sans-serif}footer{margin-top:36px;border-top:1px solid #384453;padding-top:24px;font-size:14px}
</style>
<main>
<header><strong><svg viewBox="0 0 44 34" aria-hidden="true"><path d="M0 17H10L16 3 24 31 31 12 36 17H44"/></svg>Pulse</strong><a href="${source}">Source code ↗</a></header>
<h1>Benchmark your PC.</h1>
<p>Measure CPU, graphics, memory and storage performance with Pulse 3.2. Run tests offline, compare past runs and save a PDF report.</p>
<section aria-label="Downloads">
<a href="${files}/Pulse-3.2-Windows-x64.zip"><span>↓</span>Windows x64<small>Windows 10 or 11 · Portable ZIP · 3.1 MiB</small></a>
<a href="${files}/pulse-benchmark_3.2.0-1_amd64.deb"><span>↓</span>Debian amd64<small>Debian 12 or 13 · DEB · 2.6 MiB</small></a>
</section>
<small>Extract the full ZIP on Windows. Both packages are unsigned by the operating system. <a href="${files}/Pulse-3.2-SHA256SUMS.txt">Verify SHA-256 hashes</a></small>
<h2>Updates and private sync</h2>
<p>Use this site's origin as <code>PULSE_URL</code>. Check the <a href="${repo}/blob/${build}/Pulse-update-key.txt">public verification key</a> on GitHub before enabling signed updates. History sync and leaderboard access require a private member token. Uploads are optional.</p>
<footer><a href="${repo}/blob/feature/pulse-3.2/cloud/README.md">Setup guide</a><a href="/health">Service status</a><a href="${repo}/issues">Report an issue</a></footer>
</main></html>`, {headers: {
    'Content-Type':'text/html; charset=utf-8',
    'Content-Security-Policy':"default-src 'none'; style-src 'unsafe-inline'; base-uri 'none'; frame-ancestors 'none'; form-action 'none'",
    'Cache-Control':'public, max-age=300',
    'Referrer-Policy':'no-referrer',
    'X-Content-Type-Options':'nosniff'
  }});
}
