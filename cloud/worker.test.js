import test from 'node:test';
import assert from 'node:assert/strict';
import {validRun} from './worker.js';
test('only the four permitted fields and bounded numeric measurements are accepted',()=>{
 const report={version:'3.1.0',platform:'linux-amd64',profile:'Extended',values:Array(12).fill(1)};
 assert.ok(validRun(report));
 for(const change of [{who:'test'},{values:[0]},{values:Array(12).fill(null)},{values:Array(12).fill(-1)},{version:'a'},{platform:'some-pc'},{profile:'custom'}])assert.ok(!validRun({...report,...change}));
});
