import { readFileSync } from 'node:fs'
import assert from 'node:assert/strict'
const source=readFileSync(new URL('../frontend/app.js',import.meta.url),'utf8')
const code=source.slice(source.indexOf('let swingNoticeKey='),source.indexOf('function renderCap('))
const data=new Map()
const store={getItem:k=>data.get(k),setItem:(k,v)=>data.set(k,v)}
function panel(storage=store){
 const nodes={'#swing-owner':{},'#swing-notice':{hidden:true}}
 const render=Function('$','localStorage','sessionStorage',code+';return renderSwingOwner')(id=>nodes[id],storage,storage)
 return {render,owner:nodes['#swing-owner'],notice:nodes['#swing-notice']}
}
const rt={service:true,route:'legacy',localify:true,fix:1,configRevision:1}
const idle={route:'idle'}
const conflict={route:'conflict'}
const mismatch={...rt,mismatch:true}
for(const storage of [store,null]){
 const {render,owner,notice}=panel(storage)
 render({service:true,route:'stage'},'run1')
 assert.equal(owner.textContent,'Stage 独立运行')
 render(rt,'run1')
 assert.match(notice.textContent,/Stage 设置/)
 notice.textContent='dismissed'
 render({...rt,route:'policy',configRevision:2},'run1')
 assert.equal(notice.textContent,'dismissed')
 render(idle,'run1')
 assert.equal(notice.hidden,true)
 assert.equal(owner.textContent,'仅影响舞台演员')
 render(rt,'run1')
 assert.equal(notice.hidden,true)
 assert.equal(owner.textContent,'Stage 设置优先')
 for(let i=0;i<2;i++){
  render(mismatch,'run1')
  assert.match(notice.textContent,/未完全/)
  assert.equal(notice.hidden,false)
  notice.textContent='dismissed'
  render(mismatch,'run1')
  assert.equal(notice.textContent,'dismissed')
  render(conflict,'run1')
  assert.match(notice.textContent,/无法取得/)
  render(rt,'run1')
  assert.equal(notice.hidden,true)
  assert.equal(owner.textContent,'Stage 设置优先')
 }
}
const reopened=panel()
reopened.render(rt,'run1')
assert.equal(reopened.notice.hidden,true)
reopened.render(conflict,'run2')
assert.match(reopened.notice.textContent,/无法取得/)
reopened.render(rt,'run2')
assert.match(reopened.notice.textContent,/Localify/)
assert.equal(reopened.notice.hidden,false)
console.log('PASS once per game run, panel reload, silent release, live labels, recurring errors, storage fallback')
