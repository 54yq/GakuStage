import {examCover} from './exam-cover.js'
import {coverUrl} from './live-art.js'
// A song can share a scene with many other songs. Keep the authored version as the mount key.
export const endingCategory='结局舞台'
export function endingCover(entry){
 return entry.thumbnailAssetId ? coverUrl(entry.thumbnailAssetId,'png') : ''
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
const exams=new Map([
 ['env_3d_live_audition-00-00-noon',['NIA · 决赛主舞台','N.I.A · 选拔赛对战轴 · 3 个站位',nia]],
 ['env_3d_live_courtyard-00-00-noon',['初 · 学园中庭','期中考试 · 通用待机动作 · 3 个站位 · 配乐可手选',first]],
 ['env_3d_prod_hifstage-00-00-noon',['H.I.F · 决赛主舞台','HIF · 第一战动作轴 · 5 个站位 · 配乐可手选',hif]],
 ...produce.map((id,i)=>[id,['NIA · '+rooms[i],'N.I.A · '+(i<2?'室内选拔':'户外选拔')+' · 3 个站位 · 暂未确定轮次',nia]])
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
 const stages=[...data.stages]
 for(const id of produce)if(!stages.some(s=>s.id===id))stages.push({id,timeOfDay:'白天',musicTitle:''})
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
