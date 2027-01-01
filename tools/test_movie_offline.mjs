import {initMovie} from '../frontend/stage-movie.js'
import assert from 'node:assert/strict'
const fields={},prefs=new Map()
globalThis.localStorage={getItem:k=>prefs.get(k),setItem:(k,v)=>prefs.set(k,v)}
globalThis.Option=class{constructor(text,value){Object.assign(this,{text,value})}}
const get=id=>fields[id]??={id,value:'',max:'100',checkValidity(){return true},get valueAsNumber(){return Number(this.value)},options:[{value:'a'},{value:'b'}],selectedOptions:[{text:'test'}],replaceChildren(...o){this.options=o},querySelector(){return {}},classList:{toggle(){}},setAttribute(){}}
globalThis.document={getElementById:get,querySelector:get}
const field=id=>get('movie-'+id)
for(const [id,v] of Object.entries({source:'game',mode:'manual',rate:'60',size:'1440',container:'mp4',kbps:'256'}))field(id).value=v
let sent
const requests=[]; const panel=initMovie(async(method,args)=>{requests.push({method,args});sent=args;return {phase:'idle'}})
function change(id,v){field(id).value=v;field(id).onchange()}
assert(field('bars-row').hidden)
const encoders=['auto','h264_nvenc','hevc_nvenc','h264_amf','hevc_amf','h264_qsv','hevc_qsv','libx264','libx265']
assert.deepEqual(field('encoder').options.map(o=>o.value),encoders)
for(const source of ['game','clean']){
  change('source',source)
  for(const codec of encoders){
    change('encoder',codec)
    await field('toggle').onclick()
    assert.equal(sent.encoder,codec)
    assert.equal(sent.clean,source==='clean')
    assert(!sent.offline)
  }
}
change('audio','game')
change('kbps','alac')
await field('toggle').onclick()
assert.equal(sent.audioCodec,'alac')
assert(!('audioKbps' in sent))
change('audio','mute')
await field('toggle').onclick()
assert(!sent.audio && !('audioCodec' in sent))
change('audio','game')
change('container','mkv')
assert.equal(field('kbps').value,'256')
change('container','mp4')
change('kbps','320')
await field('toggle').onclick()
assert.equal(sent.audioKbps,320)
change('kbps','alac')
change('size','1602')
change('source','clean')
assert(!field('lyrics-row').hidden && !field('lyrics').checked)
field('lyrics').checked=true;field('lyrics').onchange()
change('mode','offline')
assert(!field('lyrics').checked)
field('bars').checked=true;field('bars').onchange()
change('mode','manual')
assert(field('lyrics').checked && !field('bars').checked)
await field('toggle').onclick()
assert(sent.audioCodec==='alac' && sent.size==='1602' && sent.clean && sent.lyrics && !sent.bars && !sent.offline)
change('source','game')
await field('toggle').onclick()
assert(field('bars-row').hidden && !('lyrics' in sent) && !('bars' in sent))
console.log('OK manual clean, offline isolation, window bypass')


const {readFileSync}=await import('node:fs')
const catalog=JSON.parse(readFileSync(new URL('../frontend/native_live_stages.json',import.meta.url),'utf8'))
const ids=[...catalog.stages.map(x=>x.id),'env_3d_lesson_danceroom-00-00-noon','future-live']
for(const id of ids){
  panel.update(false,id,true)
  await Promise.resolve()
  change('mode','offline')
  for(const codec of encoders)for(const fps of [60,120]){
    change('encoder',codec)
    field('fast').checked=true
    panel.update(false,id,true,fps===60?1:2)
    change('rate',String(fps))
    assert(field('fast').disabled && !field('sampling').hidden)
    field('in').value='1.125'
    field('out').value='8.5'
    requests.length=0
    await field('toggle').onclick()
    assert.equal(requests.length,2,id)
    assert.deepEqual(requests[0],{method:'stage.native.transport',args:{stageId:id,operation:'seek',seconds:1.125,pause:true}})
    assert.equal(requests[1].method,'stage.movie')
    assert.equal(sent.encoder,codec)
    assert(sent.audioCodec==='alac' && !('audioKbps' in sent))
    assert(sent.size==='1602' && !sent.fast && sent.offline && sent.clean && sent.syncPlay && sent.fps===fps && sent.inPoint===1.125 && sent.outPoint===8.5)
  }
}
panel.update(false,ids[0],true,2,{antialiasing:{active:true,mode:'taa',current:'smaa'},frameRate:{ssaa:2,fsr:0,fsrStatus:'readback'}})
assert.match(field('quality').textContent,/SMAA.*TAA 未应用.*SSAA 2×.*FSR 1.0 关闭/)
panel.update(false,ids[0],true,0,{frameRate:{ssaa:0,fsr:2,fsrStatus:'offline'}})
assert.match(field('quality').textContent,/质量 67%.*离线暂停/)
change('encoder','hevc_nvenc')
change('size','2160')
change('rate','120')
for(const control of ['target','vbr','cq','quality']){
  change('control',control)
  if(control!=='quality')field('pick-1').onclick()
  await field('toggle').onclick()
  assert.equal(sent.bitrateMbps,['target','vbr'].includes(control)?60:undefined)
  assert.equal(sent.peakMbps,control==='vbr'?100:undefined)
  assert.equal(sent.customCq,control==='cq'?14:undefined)
  if(control==='cq'){
    field('cq').value='11'
    await field('toggle').onclick()
    assert.equal(sent.customCq,11)
  }
  if(control==='vbr'){
    const before=requests.length
    field('peak').value='45'
    await field('toggle').onclick()
    assert.equal(requests.length,before)
  }
}
change('mode','offline')
field('in').value='1.125'
field('out').value='8.5'
field('fast').checked=true
change('profile','bili')
await field('toggle').onclick()
assert(!sent.fast)
assert(sent.offline && sent.clean && sent.nvencP7 && sent.fps===120 && sent.size==='2160')
assert(sent.encoder==='hevc_nvenc' && sent.format==='mp4' && sent.audioCodec==='alac')
assert(sent.rateControl==='vbr' && sent.bitrateMbps===80 && sent.peakMbps===120)
assert(sent.inPoint===1.125 && sent.outPoint===8.5)
const standard={...sent}
assert(!('lightSharpen' in standard))
change('profile','bili-light')
await field('toggle').onclick()
assert.deepEqual(sent,{...standard,lightSharpen:true})
change('profile','bili-light-60')
await field('toggle').onclick()
assert.deepEqual(sent,{...standard,lightSharpen:true,bitrateMbps:60,peakMbps:90})
change('profile','bili-light')
await field('toggle').onclick()
assert.deepEqual(sent,{...standard,lightSharpen:true})
change('profile','bili')
await field('toggle').onclick()
assert.deepEqual(sent,standard)
change('profile','custom')
assert.equal(field('control').value,'quality')
change('mode','manual')
change('encoder','libx264')
change('size','1080')
field('out').value=''
change('profile','bili')
assert.equal(field('profile').value,'bili')
assert.equal(field('out').value,'100.000')
assert.equal(field('mode').value,'offline')
change('mode','manual')
assert.equal(field('encoder').value,'libx264')
assert.equal(field('size').value,'1080')
change('profile','bili-light')
change('profile','bili')
change('profile','bili-light-60')
change('profile','custom')
assert.equal(field('mode').value,'manual')
assert.equal(field('encoder').value,'libx264')
change('profile','bili-light')
field('pick-1').onclick()
assert.equal(field('profile').value,'custom')
await field('toggle').onclick()
assert(!sent.nvencP7 && !sent.lightSharpen && sent.bitrateMbps===60)
console.log(ids.length,'stage IDs, 60/120 FPS,',encoders.length,'encoder options, offline UI requests OK')
