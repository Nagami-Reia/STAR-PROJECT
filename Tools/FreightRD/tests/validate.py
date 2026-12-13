# Optional stricter, independent JSON Schema check.
import json, pathlib, subprocess
from jsonschema import Draft202012Validator as V
P=pathlib.Path
def read(p):return json.loads(P(p).read_text())
def check(key,data):V(read('base/'+key+'.schema.json')).validate(data)
for f in P('base').glob('*.schema.json'):V.check_schema(read(f))
check('input',read('base/aster.json'))
for item in read('../../Config/LogisticsEconomy.json')['cargo']:check('cargo',item)
if P('demo/example.json').exists():check('integrated',read('demo/example.json'))
if P('economy/experiments.json').exists():
 for row in read('economy/experiments.json')['industry']:check('economy',row)
if P('design').exists():check('design',dict(language='zh',screen='Missions'))
for folder,key,call in [('facility','facility','queue(fixture())'),('route','plan','optimize(fixture()).best')]:
 if P(folder).exists():
  run="import {fixture} from './base/core.mjs';import {"+call.split('(')[0]+"} from './"+folder+"/lab.mjs';console.log(JSON.stringify("+call+"))"
  check(key,json.loads(subprocess.check_output(['node','--input-type=module','-e',run])))
print('Schemas and available outputs validated')
