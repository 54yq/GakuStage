// A song can share a scene with many other songs. Keep the authored version as the mount key.
export const endingCategory='结局舞台'
export function endingCover(entry){
 return entry.thumbnailAssetId ? './covers/'+entry.thumbnailAssetId+'.png' : ''
}
export function songCatalog(data) {
 const songs=new Map()
 for(const card of data.endings??[]){
  for(const entry of card.endingChoices){
   const choices=songs.get(entry.artId)??[]
   choices.push({...entry,number:card.id.slice(-2),actorName:entry.label.split(' · ')[0]})
   songs.set(entry.artId,choices)
  }
 }
 return data.stages.map(stage=>({
  ...stage,
  category:stage.category===endingCategory?'独立舞台':stage.category,
  regularDuration:stage.duration,
  endingChoices:songs.get(stage.id)
 }))
}
export function inCategory(stage,category){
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
