import {readFileSync} from 'node:fs';
import {withNetwork,fixture} from './core.mjs';
const read=path=>JSON.parse(readFileSync(path));
const d=process.argv[3]?read(process.argv[3]):fixture();
if(!process.argv[3])d.contracts=[d.contracts[0]];
console.log(JSON.stringify(withNetwork(d,read(process.argv[2])),null,2));
