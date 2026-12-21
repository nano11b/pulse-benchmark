// Generate the production config beside wrangler.jsonc for correct relative paths.
// Never load .dev.vars or copy a local testing secret into this file.
import {readFileSync, writeFileSync} from 'node:fs';
const database_id = process.env.PULSE_D1_ID || '';
if (!/^[a-f0-9]{8}(?:-[a-f0-9]{4}){3}-[a-f0-9]{12}$/i.test(database_id) ||
    !/[1-9a-f]/i.test(database_id)) {
  throw new Error('Set PULSE_D1_ID to the UUID of your production database');
}
const config = JSON.parse(readFileSync(new URL('wrangler.jsonc',import.meta.url),'utf8'));
config.d1_databases[0].database_id = database_id;
delete config.assets;
config.observability.redact_query_string = true;
writeFileSync(new URL('wrangler.production.json',import.meta.url),
  JSON.stringify(config,null,2)+'\n',{mode:0o600});
