import { characterName } from './stage-characters.js'

export function identity(person){
 const head=(person?.label??'').split('|')[0].trim()
 return characterName(head)||head
}
// Match by the face identity of the bound actor first, then by roster order.
export function matchEndingSinger(song,number,state,manual){
 const people=state?.performers??[]
 const selected=people.find(p=>p.id===(manual??state?.presetCast?.[0]))
 const choices=song.endingChoices.filter(v=>v.number===number)
 for(const p of selected?[selected]:people){
  const match=choices.find(v=>v.actorName===identity(p))
  if(match)return match
 }
 return undefined
}
export function endingActor(state,choice,manual,previous){
 const people=state.performers??[]
 if(manual===0)return 0
 return people.find(p=>p.id===manual)?.id ??
  people.find(p=>identity(p)===choice.actorName)?.id ??
  people.find(p=>p.id===previous)?.id ?? people[0]?.id
}

// A packaged timeline owns the motion tracks and layout, independently of the singer.
export function sharesEndingPerformance(a,b){
 return !!a?.timeline && a.timeline===b?.timeline && a.scene===b.scene &&
  a.artId===b.artId && a.number===b.number && a.duration>0 && a.duration===b.duration
}

// Restore compatible state only after a full mount.
export async function bindEnding(request,loaded,choice,prior,manual,lateSinger){
 let next=loaded
 function verify(){
  if(next.mountStatus!==1||next.activeStageId!==choice.scene||next.performanceVersion!==choice.version)
   throw new Error('结局演出已变化，已停止恢复旧演出设置。')
 }
 async function send(method,params){
  next=await request(method,params)
  verify()
 }
 const set=(target,fields)=>send('stage.performance.set',{target,...fields})
 verify()
 if(next.autoVocalActor)await set('autoVocalActor',{enabled:false})
 const actor=endingActor(next,lateSinger??choice,manual,prior?.presetCast?.[0])
 if(actor && (next.performanceActorSlots?.[0]??next.actorPresetReady)){
  if(next.presetCast?.[0]!==actor)await set('actor',{slot:0,actor})
  const mark=next.performancePlacements?.[0],offset=prior?.performancePlacements?.[0]
  if(mark?.ready&&mark.hasLayout){
   const {x=0,y=0,z=0,yaw=0}=offset??{}
   await set('placement',{slot:0,reset:true,followLayout:offset?.followLayout!==false,x,y,z,yaw})
  }
 }
 if(!prior)return next
 for(const [key,available,enabled] of [['lightingGroup','availableLightingGroups','enabledLightingGroups'],['track','availableStageTracks','enabledTracks']]){
  const changes=prior[available]&next[available]&(prior[enabled]^next[enabled])
  for(let track=0;track<32;++track)if(changes&(1<<track))
   await send('stage.console.settings',{key,track,value:!!(prior[enabled]&(1<<track))})
 }
 if(next.endingCameraCount===6&&prior.endingCameraCount===6&&Number.isInteger(prior.endingCameraIndex)&&prior.endingCameraIndex!==next.endingCameraIndex)
  await set('endingCamera',{index:prior.endingCameraIndex})
 if(next.cameraPresetReady){
  for(const target of ['cameraHeightCm','cameraMagnification','cameraFocusM','cameraBlur']){
   const value=prior.cameraFine?.[target]
   if(Number.isFinite(value)&&next.cameraFine&&value!==next.cameraFine[target])await set(target,{value})
  }
  if(!prior.presetCameraSuspended&&!next.presetCameraSuspended&&typeof prior.presetCameraRequested==='boolean'&&next.presetCameraRequested!==prior.presetCameraRequested)
   await set('camera',{enabled:prior.presetCameraRequested})
 }
 if(next.presetCast?.[0]){
  const before=prior.actorFineTuning?.[0],now=next.actorFineTuning?.[0]
  if(before?.actorWindReady&&now?.actorWindReady&&before.actorWindEnabled!==now.actorWindEnabled)
   await set('actorWind',{slot:0,enabled:before.actorWindEnabled})
  if(before?.proportion?.enabled!==undefined&&now?.proportion&&before.proportion.enabled!==now.proportion.enabled)
   await set('actorProportion',{slot:0,enabled:before.proportion.enabled})
  const face=prior.actorFaceOptions?.[0]?.selected,options=next.actorFaceOptions?.[0]
  if(face&&face!=='auto'&&options?.choices?.length&&(face==='none'||options.choices.includes(face)))
   await set('actorFace',{slot:0,face})
 }
 if(Number.isFinite(prior.time)&&next.duration>0){
  const seconds=Math.min(Math.max(0,prior.time),Math.max(0,next.duration-1/60))
  await send('stage.native.transport',{operation:'seek',seconds,pause:true,stageId:choice.scene})
  if(prior.playing)await send('stage.native.transport',{operation:'play',value:true,stageId:choice.scene})
 }
 return next
}
