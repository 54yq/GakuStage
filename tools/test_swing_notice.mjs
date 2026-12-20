import { readFileSync } from 'node:fs'
import assert from 'node:assert/strict'
const source=readFileSync(new URL('../frontend/app.js',import.meta.url),'utf8')
const nodes={'#swing-owner':{},'#swing-notice':{}}
const render=Function('$',"let swingNoticeKey='';"+source.slice(source.indexOf('function renderSwingOwner'),source.indexOf('function renderCap('))+';return renderSwingOwner')(id=>nodes[id])
const notice=nodes['#swing-notice']
render({service:true,route:'stage'})
assert.equal(nodes['#swing-owner'].textContent,'Stage 独立运行')
for(const route of ['legacy','policy']){
 const rt={service:true,route,localify:true,fix:1,configRevision:1}
 render(rt)
 assert.match(notice.textContent,/Stage 设置/)
 notice.textContent='dismissed'
 render(rt)
 assert.equal(notice.textContent,'dismissed')
 render({...rt,configRevision:2})
 assert.match(notice.textContent,/Localify/)
 render({...rt,mismatch:true})
 assert.match(notice.textContent,/未完全/)
}
render({route:'conflict'})
assert.match(notice.textContent,/无法取得/)
render({route:'idle'})
assert.equal(notice.hidden,true)
console.log('pass: standalone, priority, deduplication, config change, mismatch, conflict and exit')
