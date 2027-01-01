import {examCover} from './exam-cover.js'
// A song can share a scene with many other songs. Keep the authored version as the mount key.
export const endingCategory='结局舞台'
export function endingCover(entry){
 return entry.thumbnailAssetId || ''
}
// Only these base profiles have a dedicated actor or venue track.
// Never infer the playback mode from a shared ending scene.
export const examCategory='考试舞台'
const muted=['','无配乐']
const music=(id,title)=>['sud_bgm_produce_'+id,title]
const nia=[music('2nd-audition-001','NIA 对战'),muted]
const first=[muted,...[1,2,3,4].map(i=>music('audition-0'+i,'初 · 考试 0'+i))]
const hif=['第一战 · 通用','第一战 · 咲季','第一战 · 手毬','第一战 · 佑芽','第一战 · 广','第一战 · 千奈','最终战 · 咲季','最终战 · 星南','最终战 · 通用']
  .map((name,i)=>music('3rd-final-audition-0'+(i+1),'HIF · '+name))
hif.push(music('3rd-selection-audition-01','HIF · 选拔赛'),muted)
// Keep the associated mode first and let any exam switch to another soundtrack.
const tracksFor=preferred=>Array.from(new Map([...preferred,...nia,...first,...hif]))
const rooms=['室内选拔厅','隔音试演室','露天会场 A','露天会场 B']
const produce=rooms.map((_,i)=>'env_3d_prod_audition-0'+i+'-00-noon')
const niaFinal='env_3d_live_audition-00-00-noon'
const hifFinal='env_3d_prod_hifstage-00-00-noon'
const screens=[['','普通'],['-exam-easy','简单'],['-exam-hard','困难'],['-exam-veryhard','极难']]
const variants=new Map([
 [niaFinal,screens.slice(1).map(([suffix])=>niaFinal+suffix)],
 [produce[2],screens.slice(1,3).map(([suffix])=>produce[2]+suffix)],
 [hifFinal,[hifFinal+'-exam-final02']]
])
const exams=new Map([
 ...screens.map(([suffix,label])=>[niaFinal+suffix,['NIA · 决赛 · '+label,'Live 场地 · '+label+'难度大屏 · 3 个站位',nia]]),
 ['env_3d_live_courtyard-00-00-noon',['初 · 期中考试','学园中庭 · 白天 · 3 个站位 · 配乐可手选',first]],
 ['env_3d_live_courtyard-00-00-evening',['初 · 期末考试','学园中庭 · 傍晚 · 3 个站位 · 配乐可手选',first]],
 ['env_3d_live_courtyard-00-01-noon',['H.I.F · 选拔赛','学园中庭 · 选拔赛布景 · 3 个站位',[hif[9],...hif]]],
 [hifFinal,['H.I.F · 决赛第一战','HIF · 第一战动作轴 · 5 个站位 · 配乐可手选',hif]],
 [hifFinal+'-exam-final02',['H.I.F · 决赛第二战','HIF · 第二战动作轴 · 1 个站位 · 配乐可手选',[hif[8],...hif]]],
 ...produce.slice(0,2).map((id,i)=>[id,['NIA · '+rooms[i],'N.I.A · 第'+(i+1)+'轮选拔 · 3 个站位',nia]]),
 ...screens.map(([suffix,label],i)=>{
  const room=i===3?3:2
  return [produce[room]+(room===2?suffix:''),['NIA · '+rooms[room]+' · '+label,'决赛 · 原版灯光与大屏 · 3 个站位',nia]]
 })
])
export function songCatalog(data,media={}) {
 const songs=new Map()
 for(const card of data.endings??[]){
  for(const entry of card.endingChoices){
   const choices=songs.get(entry.artId)??[]
   choices.push({...entry,number:card.id.slice(-2),actorName:entry.label.split(' · ')[0]})
   songs.set(entry.artId,choices)
  }
 }
 const scenes=[...data.stages]
 for(const id of produce)if(!scenes.some(s=>s.id===id))scenes.push({id,timeOfDay:'白天',musicTitle:''})
 const stages=scenes.flatMap(stage=>[stage,...(variants.get(stage.id)??[])
  .filter(id=>!scenes.some(s=>s.id===id))
  .map(id=>({id,examScene:stage.id,timeOfDay:stage.timeOfDay,musicTitle:''}))])
 return stages.map(stage=>{
  const exam=exams.get(stage.id)
  const art=media[stage.id]
  const duration=stage.duration??art?.duration
  return {
  ...art,
  ...stage,
  hiddenVenue: !exam && [endingCategory,'独立舞台',examCategory].includes(stage.category),
  ...(exam ? {category:examCategory,examCover:examCover(stage.id),displayName:exam[0],association:exam[1],examTracks:tracksFor(exam[2]),examMusic:exam[2][0][0]} : {}),
  duration,
  regularDuration:duration,
  endingChoices:songs.get(stage.id)
  }
 })
}
export function inCategory(stage,category){
 if(stage.hiddenVenue)return false
 return category===endingCategory ? !!stage.endingChoices?.length : category==='ALL'||stage.category===category
}
export function findEnding(song,number,actor){
 const choices=song.endingChoices?.filter(v=>v.number===number)??[]
 return choices.find(v=>v.actor===actor)??choices[0]
}
export function place(v){
 const key=v.scene.split('_').pop().split('-')[0]
 return {courtyard:'学园中庭',audition:'选拔赛主舞台',unit003:'组合曲 #003',rooftop:'天台',schoolgarden:'学园花园',danceroom:'训练室'}[key]??'单人'
}
