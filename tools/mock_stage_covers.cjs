// Headless panel tests start with an empty UI/covers. Supply only requested keys.
const assert=require('node:assert/strict')
const {createHash}=require('node:crypto')
module.exports=async function mockCovers(page,data) {
 const sources=data.coverSources
 const digests=Object.fromEntries(Object.entries(sources).map(([key,name])=>
   [key,createHash('md5').update(name).digest('hex')]))
 const hashSet=new Set(Object.values(digests))
 const sample=await page.evaluate(()=>{
   const canvas=document.createElement('canvas')
   canvas.width=256
   canvas.height=128
   return canvas.toDataURL().split(',')[1]
 })
 await page.route('**/covers/**',route=>{
   const digest=route.request().url().match(/\/octo-([0-9a-f]{32})\.png$/)?.[1]
   assert(hashSet.has(digest),route.request().url())
   return route.fulfill({contentType:'image/png',body:Buffer.from(sample,'base64')})
 })
 await page.addInitScript(map=>{
   window.coverRequests=[]
   window.coverReply=keys=>{
     window.coverRequests.push(keys)
     return Object.fromEntries(keys.map(key=>[key,map[key]]))
   }
 },digests)
 return key=>'./covers/octo-'+digests[key]+'.png'
}
