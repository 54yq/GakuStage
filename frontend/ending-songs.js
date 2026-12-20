// A song can share a scene with many other songs. Keep the authored version as the mount key.
export const endingCategory='结局舞台'
export function endingCover(entry){
 return entry.thumbnailAssetId ? './covers/'+entry.thumbnailAssetId+'.png' : ''
}
export function songCatalog(data) {
 const songs=new Map()
 const endingScenes=new Set()
 for(const card of data.endings??[]){
  for(const entry of card.endingChoices){
   endingScenes.add(entry.scene)
   const choices=songs.get(entry.artId)??[]
   choices.push({...entry,number:card.id.slice(-2),actorName:entry.label.split(' · ')[0]})
   songs.set(entry.artId,choices)
  }
 }
 return data.stages.map(stage=>({
  ...stage,
  // Keep resource entries and their indices for availability, downloads and old saves.
  hiddenVenue: (stage.category===endingCategory || stage.category==='独立舞台') &&
   (endingScenes.has(stage.id) || stage.id==='env_3d_adv_danceroom-00-00-noon'),
  category:stage.category===endingCategory?'独立舞台':stage.category,
  regularDuration:stage.duration,
  endingChoices:songs.get(stage.id)
 }))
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

// Remember the originating song even when multiple songs share a venue.
export const venueOnly = version => version?.startsWith('venue-ending-') === true
export function resolveChoice(song,version){
 const only=venueOnly(version)
 const key=only?version.slice(6):version
 const entry=song?.endingChoices?.find(v=>v.version===key)
 return entry&&only?{...entry,version,stageOnly:true,duration:0,timeline:entry.scene}:entry
}
export function venueChoices(song){
 const unique=new Map()
 for(const entry of song.endingChoices){
  if(!unique.has(entry.scene))unique.set(entry.scene,entry)
 }
 return [...unique.values()]
}
