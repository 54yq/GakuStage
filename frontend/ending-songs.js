// A song can share a scene with many other songs. Keep the authored version as the mount key.
export const endingCategory='结局舞台'
export function endingCover(entry){
 return entry.thumbnailAssetId ? './covers/'+entry.thumbnailAssetId+'.png' : ''
}
// Only these base profiles have a dedicated actor or venue track.
// Never infer the playback mode from a shared ending scene.
export const examCategory='考试舞台'
const exams=new Map([
 ['env_3d_live_audition-00-00-noon',['NIA 选拔赛主舞台','N.I.A · 选拔赛 · 循环动作 A–D · 3 个站位']],
 ['env_3d_live_courtyard-00-00-noon',['学园中庭（白天）','中庭 · 摄影站位 · 当前使用 Live 灯效与音源']],
 ['env_3d_live_hifstage-00-00-noon',['H.I.F 主舞台','HIF · 循环动作 A–D · 5 个站位']]
])
export function songCatalog(data) {
 const songs=new Map()
 for(const card of data.endings??[]){
  for(const entry of card.endingChoices){
   const choices=songs.get(entry.artId)??[]
   choices.push({...entry,number:card.id.slice(-2),actorName:entry.label.split(' · ')[0]})
   songs.set(entry.artId,choices)
  }
 }
 return data.stages.map(stage=>{
  const exam=exams.get(stage.id)
  return {
  ...stage,
  hiddenVenue: !exam && [endingCategory,'独立舞台',examCategory].includes(stage.category),
  ...(exam ? {category:examCategory,displayName:exam[0],association:exam[1]} : {}),
  regularDuration:stage.duration,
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
